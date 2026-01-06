#!/usr/bin/env python3
"""
Speech-to-Text транскрибация с использованием Whisper Base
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

# Установка зависимостей:
# pip install pywhispercpp

try:
    from pywhispercpp.model import Model
except ImportError:
    print("Ошибка: pywhispercpp не установлен")
    print("Установите: pip install pywhispercpp")
    sys.exit(1)

# Настройка логирования
logging.basicConfig(
    level=logging.INFO,
    format='%(asctime)s - %(levelname)s - %(message)s'
)
logger = logging.getLogger(__name__)

class WhisperTranscriber:
    def __init__(self, model_name='base', n_threads=8):
        """
        Инициализация Whisper модели
        """
        try:
            self.model = Model(model_name, n_threads=n_threads)
            logger.info(f"Whisper модель '{model_name}' загружена")
        except Exception as e:
            logger.error(f"Ошибка загрузки модели: {e}")
            raise
    
    def convert_audio_format(self, input_path: Path) -> Path:
        """
        Конвертация аудио в формат, поддерживаемый Whisper
        Whisper ожидает 16-bit PCM, а у нас 32-bit float
        """
        logger.info(f"Конвертация аудио формата: {input_path}")
        
        # Создаем временный файл
        with tempfile.NamedTemporaryFile(suffix='.wav', delete=False) as temp_file:
            temp_path = Path(temp_file.name)
        
        try:
            # Конвертация с помощью ffmpeg
            cmd = [
                'ffmpeg', '-y',  # -y для перезаписи
                '-i', str(input_path),  # входной файл
                '-acodec', 'pcm_s16le',  # 16-bit PCM
                '-ar', '16000',  # 16kHz
                '-ac', '1',  # моно
                str(temp_path)
            ]
            
            result = subprocess.run(cmd, capture_output=True, text=True)
            
            if result.returncode != 0:
                raise RuntimeError(f"FFmpeg ошибка: {result.stderr}")
            
            logger.info(f"Аудио сконвертировано: {temp_path}")
            return temp_path
            
        except Exception as e:
            # Удаляем временный файл при ошибке
            if temp_path.exists():
                temp_path.unlink()
            raise e
    
    def transcribe_file(self, audio_path: Path, output_format='json'):
        """
        Транскрибация аудиофайла
        
        Args:
            audio_path: путь к WAV файлу
            output_format: 'json', 'txt', 'srt'
        
        Returns:
            dict или str с результатом транскрипции
        """
        if not audio_path.exists():
            raise FileNotFoundError(f"Аудиофайл не найден: {audio_path}")
        
        logger.info(f"Начало транскрипции: {audio_path}")
        
        # Конвертация аудио формата если нужно
        converted_path = None
        try:
            # Проверяем формат аудио
            probe_cmd = ['ffprobe', '-v', 'quiet', '-show_streams', '-select_streams', 'a:0', str(audio_path)]
            result = subprocess.run(probe_cmd, capture_output=True, text=True)
            
            # Если формат 32-bit float, конвертируем
            if 'pcm_f32le' in result.stdout:
                converted_path = self.convert_audio_format(audio_path)
                work_path = converted_path
            else:
                work_path = audio_path
            
            # Транскрипция с таймстемпами и confidence
            segments = self.model.transcribe(
                str(work_path),
                language='ru',  # Русский язык
                extract_probability=True,
                print_progress=True
            )
            
            # Конвертация в удобный формат
            result = {
                'file': str(audio_path),
                'transcription_time': datetime.now().isoformat(),
                'language': 'ru',
                'segments': []
            }
            
            full_text = []
            
            for i, segment in enumerate(segments):
                segment_data = {
                    'id': i + 1,
                    'start': float(segment.t0),
                    'end': float(segment.t1),
                    'duration': float(segment.t1 - segment.t0),
                    'text': segment.text.strip(),
                    'confidence': float(segment.probability) if hasattr(segment, 'probability') else None
                }
                result['segments'].append(segment_data)
                full_text.append(segment.text.strip())
            
            # Полный текст
            result['full_text'] = ' '.join(full_text)
            result['total_duration'] = max([seg['end'] for seg in result['segments']]) if result['segments'] else 0
            
            logger.info(f"Транскрипция завершена: {len(result['segments'])} сегментов")
            
            # Возврат в нужном формате
            if output_format == 'json':
                return result
            elif output_format == 'txt':
                return self._format_txt(result)
            elif output_format == 'srt':
                return self._format_srt(result)
            elif output_format == 'md':
                return self._format_markdown(result)
            else:
                raise ValueError(f"Неподдерживаемый формат: {output_format}")
                
        finally:
            # Удаляем временный файл
            if converted_path and converted_path.exists():
                converted_path.unlink()
                logger.info(f"Временный файл удален: {converted_path}")
    
    def _format_txt(self, result):
        """Форматирование в простой текст"""
        output = f"Транскрипция: {result['file']}\n"
        output += f"Дата: {result['transcription_time']}\n"
        output += f"Язык: {result['language']}\n"
        output += f"Длительность: {result['total_duration']:.2f} сек\n"
        output += "-" * 50 + "\n\n"
        
        for segment in result['segments']:
            output += f"[{segment['start']:.2f}s - {segment['end']:.2f}s] {segment['text']}\n"
        
        output += "\n" + "-" * 50 + "\n"
        output += "Полный текст:\n"
        output += result['full_text']
        
        return output
    
    def _format_srt(self, result):
        """Форматирование в SRT (субтитры)"""
        srt_content = []
        
        for segment in result['segments']:
            start_time = self._seconds_to_srt_time(segment['start'])
            end_time = self._seconds_to_srt_time(segment['end'])
            
            srt_content.append(f"{segment['id']}")
            srt_content.append(f"{start_time} --> {end_time}")
            srt_content.append(segment['text'])
            srt_content.append("")  # Пустая строка между сегментами
        
        return "\n".join(srt_content)
    
    def _format_markdown(self, result):
        """Форматирование в Markdown"""
        from datetime import datetime
        
        # Извлекаем имя файла без расширения
        file_name = Path(result['file']).stem
        transcription_date = datetime.fromisoformat(result['transcription_time']).strftime('%d.%m.%Y %H:%M')
        
        markdown = f"""# 📝 Транскрипция: {file_name}

## 📊 Информация

| Параметр | Значение |
|----------|----------|
| 📁 Файл | `{result['file']}` |
| 🕐 Дата | {transcription_date} |
| 🌍 Язык | {result['language'].upper()} |
| ⏱️ Длительность | {result['total_duration']:.2f} сек |
| 📝 Сегментов | {len(result['segments'])} |

---

## 🎯 Транскрипция с таймстемпами

"""
        
        for segment in result['segments']:
            start_time = segment['start']
            end_time = segment['end']
            confidence = segment.get('confidence', 0)
            
            # Иконка для confidence
            if confidence >= 0.8:
                confidence_icon = "🟢"
            elif confidence >= 0.6:
                confidence_icon = "🟡"
            else:
                confidence_icon = "🔴"
            
            markdown += f"### [{start_time:.1f}s - {end_time:.1f}s] {confidence_icon} {confidence:.2f}\n\n"
            markdown += f"> {segment['text']}\n\n"
            markdown += "---\n\n"
        
        markdown += f"""## 📄 Полный текст

{result['full_text']}

---

## 📈 Статистика

- **Средняя длительность сегмента**: {result['total_duration']/len(result['segments']):.1f} сек
- **Средняя confidence**: {sum(s.get('confidence', 0) for s in result['segments'])/len(result['segments']):.2f}
- **Темп речи**: ~{len(result['full_text'].replace(' ', '').replace('-', '').replace('*', ''))/result['total_duration']*60:.0f} символов в минуту

---

*Сгенерировано с помощью Whisper Base модели • {transcription_date}*
"""
        
        return markdown
    
    def _seconds_to_srt_time(self, seconds):
        """Конвертация секунд в формат SRT времени"""
        hours = int(seconds // 3600)
        minutes = int((seconds % 3600) // 60)
        secs = int(seconds % 60)
        millisecs = int((seconds % 1) * 1000)
        return f"{hours:02d}:{minutes:02d}:{secs:02d},{millisecs:03d}"

def main():
    """Главная функция"""
    parser = argparse.ArgumentParser(description='Транскрибация аудио с помощью Whisper')
    parser.add_argument('audio_file', help='Путь к аудиофайлу')
    parser.add_argument('-o', '--output', help='Выходной файл (по умолчанию: audio_file.json)')
    parser.add_argument('-f', '--format', choices=['json', 'txt', 'srt', 'md'], 
                       default='json', help='Формат вывода')
    parser.add_argument('-m', '--model', default='base', 
                       choices=['tiny', 'base', 'small', 'medium', 'large'],
                       help='Whisper модель')
    parser.add_argument('-t', '--threads', type=int, default=8, 
                       help='Количество потоков')
    parser.add_argument('--output-dir', help='Директория для сохранения всех выходных файлов')
    
    args = parser.parse_args()
    
    # Путь к аудиофайлу
    audio_path = Path(args.audio_file)
    
    # Выходной файл и директория
    if args.output:
        output_path = Path(args.output)
    else:
        output_path = audio_path.with_suffix(f'.{args.format}')
    
    # Если указана output директория, создаем ее и перемещаем выходной файл
    if args.output_dir:
        output_dir = Path(args.output_dir)
        output_dir.mkdir(parents=True, exist_ok=True)
        output_path = output_dir / output_path.name
    
    try:
        # Инициализация транскрибера
        transcriber = WhisperTranscriber(args.model, args.threads)
        
        # Транскрипция
        result = transcriber.transcribe_file(audio_path, args.format)
        
        # Сохранение результата
        with open(output_path, 'w', encoding='utf-8') as f:
            if args.format == 'json':
                json.dump(result, f, ensure_ascii=False, indent=2)
            else:
                f.write(result)
        
        logger.info(f"Результат сохранен: {output_path}")
        
        # Вывод краткой информации
        if args.format == 'json':
            print(f"✅ Транскрипция завершена!")
            print(f"📁 Файл: {output_path}")
            print(f"⏱️ Длительность: {result['total_duration']:.2f} сек")
            print(f"📝 Сегментов: {len(result['segments'])}")
            print(f"🎯 Язык: {result['language']}")
        
    except Exception as e:
        logger.error(f"Ошибка: {e}")
        sys.exit(1)

if __name__ == "__main__":
    main()
