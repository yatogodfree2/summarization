#!/usr/bin/env python3
"""
Улучшенная Speech-to-Text транскрибация с поддержкой нескольких движков:
- Whisper (OpenAI) - через openai-whisper или pywhispercpp
- Vosk - офлайн решение
- OpenAI Whisper API - облачный вариант с лучшей точностью
- Постобработка для улучшения качества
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
from typing import Optional, Dict, Any
from enum import Enum

# Настройка логирования
logging.basicConfig(
    level=logging.INFO,
    format='%(asctime)s - %(levelname)s - %(message)s'
)
logger = logging.getLogger(__name__)


class TranscriptionEngine(Enum):
    """Доступные движки транскрипции"""
    WHISPER_CPP = "whisper_cpp"  # pywhispercpp (быстрый, локальный)
    WHISPER_OPENAI = "whisper_openai"  # openai-whisper (лучшая точность)
    VOSK = "vosk"  # Vosk (офлайн, легковесный)
    OPENAI_API = "openai_api"  # OpenAI API (лучшая точность, требует API ключ)


class EnhancedTranscriber:
    """
    Улучшенный транскрибер с поддержкой нескольких движков
    """
    
    def __init__(self, 
                 engine: str = 'whisper_openai',
                 model_name: str = 'base',
                 language: str = 'ru',
                 n_threads: int = 8,
                 openai_api_key: Optional[str] = None,
                 use_postprocessing: bool = True):
        """
        Инициализация транскрибера
        
        Args:
            engine: движок транскрипции ('whisper_cpp', 'whisper_openai', 'vosk', 'openai_api')
            model_name: название модели (для Whisper: tiny, base, small, medium, large-v3)
            language: язык транскрипции
            n_threads: количество потоков
            openai_api_key: API ключ OpenAI (для openai_api движка)
            use_postprocessing: использовать ли постобработку
        """
        self.engine = TranscriptionEngine(engine)
        self.model_name = model_name
        self.language = language
        self.n_threads = n_threads
        self.openai_api_key = openai_api_key
        self.use_postprocessing = use_postprocessing
        
        # Инициализация движка
        self._init_engine()
        
        logger.info(f"Транскрибер инициализирован: {self.engine.value}, модель: {model_name}")
    
    def _init_engine(self):
        """Инициализация выбранного движка"""
        if self.engine == TranscriptionEngine.WHISPER_CPP:
            try:
                from pywhispercpp.model import Model
                self.model = Model(self.model_name, n_threads=self.n_threads)
                logger.info(
                    f"Whisper CPP модель '{self.model_name}' загружена"
                )
            except ImportError:
                logger.error("pywhispercpp не установлен. Установите: pip install pywhispercpp")
                raise
            except Exception as e:
                logger.error(f"Ошибка загрузки Whisper CPP: {e}")
                raise
        
        elif self.engine == TranscriptionEngine.WHISPER_OPENAI:
            try:
                import whisper
                import torch
                # Загружаем модель
                device = "cuda" if torch.cuda.is_available() else "cpu"
                logger.info(
                    f"Загрузка Whisper модели '{self.model_name}' на {device}..."
                )
                self.model = whisper.load_model(
                    self.model_name, device=device
                )
                logger.info(
                    f"Whisper OpenAI модель '{self.model_name}' загружена"
                )
            except ImportError:
                logger.error("openai-whisper не установлен. Установите: pip install openai-whisper")
                raise
            except Exception as e:
                logger.error(f"Ошибка загрузки Whisper OpenAI: {e}")
                raise
        
        elif self.engine == TranscriptionEngine.VOSK:
            try:
                import vosk
                import json as json_lib
                
                # Определяем путь к модели Vosk
                model_path = self._get_vosk_model_path()
                if not model_path or not Path(model_path).exists():
                    raise FileNotFoundError(
                        f"Модель Vosk не найдена. Скачайте русскую модель с https://alphacephei.com/vosk/models "
                        f"и укажите путь через VOSK_MODEL_PATH"
                    )
                
                logger.info(f"Загрузка Vosk модели из {model_path}...")
                self.vosk_model = vosk.Model(model_path)
                self.vosk_rec = vosk.KaldiRecognizer(self.vosk_model, 16000)
                self.vosk_rec.SetWords(True)
                logger.info("Vosk модель загружена")
            except ImportError:
                logger.error("vosk не установлен. Установите: pip install vosk")
                raise
            except Exception as e:
                logger.error(f"Ошибка загрузки Vosk: {e}")
                raise
        
        elif self.engine == TranscriptionEngine.OPENAI_API:
            try:
                import openai
                if not self.openai_api_key:
                    raise ValueError("OpenAI API ключ не указан. Установите через openai_api_key параметр или OPENAI_API_KEY переменную окружения")
                
                openai.api_key = self.openai_api_key or os.getenv('OPENAI_API_KEY')
                if not openai.api_key:
                    raise ValueError("OpenAI API ключ не найден")
                
                logger.info("OpenAI API initialized")
            except ImportError:
                logger.error("openai не установлен. Установите: pip install openai")
                raise
            except Exception as e:
                logger.error(f"Ошибка инициализации OpenAI API: {e}")
                raise
    
    def _get_vosk_model_path(self) -> Optional[str]:
        """Получить путь к модели Vosk"""
        # Проверяем переменную окружения
        env_path = os.getenv('VOSK_MODEL_PATH')
        if env_path and Path(env_path).exists():
            return env_path
        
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
                return str(path)
        
        return None
    
    def convert_audio_format(self, input_path: Path, target_format: str = 'wav', 
                            sample_rate: int = 16000, channels: int = 1) -> Path:
        """
        Конвертация аудио в нужный формат
        
        Args:
            input_path: путь к входному файлу
            target_format: целевой формат (wav, mp3, etc.)
            sample_rate: частота дискретизации
            channels: количество каналов (1=моно, 2=стерео)
        """
        logger.info(f"Конвертация аудио: {input_path}")
        
        with tempfile.NamedTemporaryFile(suffix=f'.{target_format}', delete=False) as temp_file:
            temp_path = Path(temp_file.name)
        
        try:
            cmd = [
                'ffmpeg', '-y',
                '-i', str(input_path),
                '-acodec', 'pcm_s16le',
                '-ar', str(sample_rate),
                '-ac', str(channels),
                str(temp_path)
            ]
            
            result = subprocess.run(cmd, capture_output=True, text=True)
            
            if result.returncode != 0:
                raise RuntimeError(f"FFmpeg ошибка: {result.stderr}")
            
            logger.info(f"Аудио сконвертировано: {temp_path}")
            return temp_path
            
        except Exception as e:
            if temp_path.exists():
                temp_path.unlink()
            raise e
    
    def transcribe_file(self, audio_path: Path, output_format: str = 'json') -> Any:
        """
        Транскрибация аудиофайла
        
        Args:
            audio_path: путь к аудиофайлу
            output_format: формат вывода ('json', 'txt', 'srt', 'md')
        
        Returns:
            dict или str с результатом транскрипции
        """
        if not audio_path.exists():
            raise FileNotFoundError(f"Аудиофайл не найден: {audio_path}")
        
        logger.info(f"Начало транскрипции: {audio_path} (движок: {self.engine.value})")
        
        converted_path = None
        try:
            # Конвертируем аудио если нужно
            work_path = self._prepare_audio(audio_path)
            if work_path != audio_path:
                converted_path = work_path
            
            # Транскрипция в зависимости от движка
            if self.engine == TranscriptionEngine.WHISPER_CPP:
                result = self._transcribe_whisper_cpp(work_path)
            elif self.engine == TranscriptionEngine.WHISPER_OPENAI:
                result = self._transcribe_whisper_openai(work_path)
            elif self.engine == TranscriptionEngine.VOSK:
                result = self._transcribe_vosk(work_path)
            elif self.engine == TranscriptionEngine.OPENAI_API:
                result = self._transcribe_openai_api(work_path)
            else:
                raise ValueError(f"Неподдерживаемый движок: {self.engine}")
            
            # Постобработка
            if self.use_postprocessing:
                result = self._postprocess(result)
            
            # Форматирование вывода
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
            if converted_path and converted_path.exists():
                converted_path.unlink()
                logger.info(f"Временный файл удален: {converted_path}")
    
    def _prepare_audio(self, audio_path: Path) -> Path:
        """Подготовка аудио для транскрипции"""
        # Проверяем формат
        probe_cmd = ['ffprobe', '-v', 'quiet', '-show_streams', '-select_streams', 'a:0', str(audio_path)]
        result = subprocess.run(probe_cmd, capture_output=True, text=True)
        
        # Если формат не подходит, конвертируем
        needs_conversion = False
        if 'pcm_f32le' in result.stdout:
            needs_conversion = True
        elif self.engine == TranscriptionEngine.VOSK:
            # Vosk требует 16kHz моно
            needs_conversion = True
        
        if needs_conversion:
            return self.convert_audio_format(audio_path)
        return audio_path
    
    def _transcribe_whisper_cpp(self, audio_path: Path) -> Dict:
        """Транскрипция через Whisper CPP"""
        segments = self.model.transcribe(
            str(audio_path),
            language=self.language,
            extract_probability=True,
            print_progress=True
        )
        
        return self._format_segments(segments, audio_path)
    
    def _transcribe_whisper_openai(self, audio_path: Path) -> Dict:
        """Транскрипция через OpenAI Whisper (лучшая точность)"""
        result = self.model.transcribe(
            str(audio_path),
            language=self.language,
            task='transcribe',
            verbose=True
        )
        
        segments_data = []
        full_text = []
        
        for i, segment in enumerate(result.get('segments', [])):
            segment_data = {
                'id': i + 1,
                'start': float(segment['start']),
                'end': float(segment['end']),
                'duration': float(segment['end'] - segment['start']),
                'text': segment['text'].strip(),
                'confidence': float(segment.get('no_speech_prob', 1.0))  # Инвертируем для confidence
            }
            segments_data.append(segment_data)
            full_text.append(segment['text'].strip())
        
        return {
            'file': str(audio_path),
            'transcription_time': datetime.now().isoformat(),
            'language': result.get('language', self.language),
            'segments': segments_data,
            'full_text': ' '.join(full_text),
            'total_duration': max([seg['end'] for seg in segments_data]) if segments_data else 0,
            'engine': 'whisper_openai',
            'model': self.model_name
        }
    
    def _transcribe_vosk(self, audio_path: Path) -> Dict:
        """Транскрипция через Vosk"""
        import wave
        import json as json_lib
        
        wf = wave.open(str(audio_path), "rb")
        
        if wf.getnchannels() != 1 or wf.getcomptype() != "NONE":
            raise ValueError("Vosk требует моно WAV формат")
        
        if wf.getsampwidth() != 2:
            raise ValueError("Vosk требует 16-bit PCM")
        
        segments = []
        full_text = []
        current_segment = {'text': '', 'start': None, 'end': None}
        
        while True:
            data = wf.readframes(4000)
            if len(data) == 0:
                break
            
            if self.vosk_rec.AcceptWaveform(data):
                result = json_lib.loads(self.vosk_rec.Result())
                if 'text' in result and result['text']:
                    if current_segment['start'] is None:
                        current_segment['start'] = result.get('result', [{}])[0].get('start', 0) if result.get('result') else 0
                    current_segment['text'] += ' ' + result['text']
                    current_segment['end'] = result.get('result', [{}])[-1].get('end', 0) if result.get('result') else 0
            else:
                # Partial result можно использовать для real-time отображения
                _ = json_lib.loads(self.vosk_rec.PartialResult())
        
        # Финальный результат
        final_result = json_lib.loads(self.vosk_rec.FinalResult())
        if 'text' in final_result and final_result['text']:
            if current_segment['start'] is None:
                current_segment['start'] = 0
            current_segment['text'] += ' ' + final_result['text']
            current_segment['end'] = wf.getnframes() / wf.getframerate()
        
        if current_segment['text']:
            segments.append({
                'id': 1,
                'start': current_segment['start'] or 0,
                'end': current_segment['end'] or 0,
                'duration': (current_segment['end'] or 0) - (current_segment['start'] or 0),
                'text': current_segment['text'].strip(),
                'confidence': None
            })
            full_text.append(current_segment['text'].strip())
        
        wf.close()
        
        return {
            'file': str(audio_path),
            'transcription_time': datetime.now().isoformat(),
            'language': self.language,
            'segments': segments,
            'full_text': ' '.join(full_text),
            'total_duration': max([seg['end'] for seg in segments]) if segments else 0,
            'engine': 'vosk',
            'model': 'vosk-model-ru'
        }
    
    def _transcribe_openai_api(self, audio_path: Path) -> Dict:
        """Транскрипция через OpenAI API (лучшая точность)"""
        import openai
        
        with open(audio_path, 'rb') as audio_file:
            transcript = openai.Audio.transcribe(
                model="whisper-1",
                file=audio_file,
                language=self.language,
                response_format="verbose_json"
            )
        
        segments_data = []
        full_text = []
        
        for i, segment in enumerate(transcript.get('segments', [])):
            segment_data = {
                'id': i + 1,
                'start': float(segment['start']),
                'end': float(segment['end']),
                'duration': float(segment['end'] - segment['start']),
                'text': segment['text'].strip(),
                'confidence': None  # API не возвращает confidence
            }
            segments_data.append(segment_data)
            full_text.append(segment['text'].strip())
        
        return {
            'file': str(audio_path),
            'transcription_time': datetime.now().isoformat(),
            'language': transcript.get('language', self.language),
            'segments': segments_data,
            'full_text': transcript.get('text', ' '.join(full_text)),
            'total_duration': max([seg['end'] for seg in segments_data]) if segments_data else 0,
            'engine': 'openai_api',
            'model': 'whisper-1'
        }
    
    def _format_segments(self, segments, audio_path: Path) -> Dict:
        """Форматирование сегментов в стандартный формат"""
        result = {
            'file': str(audio_path),
            'transcription_time': datetime.now().isoformat(),
            'language': self.language,
            'segments': [],
            'engine': 'whisper_cpp',
            'model': self.model_name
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
        
        result['full_text'] = ' '.join(full_text)
        result['total_duration'] = max([seg['end'] for seg in result['segments']]) if result['segments'] else 0
        
        return result
    
    def _postprocess(self, result: Dict) -> Dict:
        """Постобработка транскрипции для улучшения качества"""
        if not result.get('segments'):
            return result
        
        logger.info("Применение постобработки...")
        
        # Улучшение пунктуации и форматирования
        try:
            # Простая постобработка: исправление пробелов, добавление точек
            for segment in result['segments']:
                text = segment['text']
                
                # Убираем лишние пробелы
                text = ' '.join(text.split())
                
                # Добавляем точку в конце если нет знаков препинания
                if text and text[-1] not in '.!?':
                    text += '.'
                
                segment['text'] = text
            
            # Обновляем полный текст
            result['full_text'] = ' '.join([seg['text'] for seg in result['segments']])
            
            logger.info("Постобработка завершена")
        except Exception as e:
            logger.warning(f"Ошибка постобработки: {e}")
        
        return result
    
    def _format_txt(self, result: Dict) -> str:
        """Форматирование в простой текст"""
        output = f"Транскрипция: {result['file']}\n"
        output += f"Движок: {result.get('engine', 'unknown')}\n"
        output += f"Модель: {result.get('model', 'unknown')}\n"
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
    
    def _format_srt(self, result: Dict) -> str:
        """Форматирование в SRT (субтитры)"""
        srt_content = []
        
        for segment in result['segments']:
            start_time = self._seconds_to_srt_time(segment['start'])
            end_time = self._seconds_to_srt_time(segment['end'])
            
            srt_content.append(f"{segment['id']}")
            srt_content.append(f"{start_time} --> {end_time}")
            srt_content.append(segment['text'])
            srt_content.append("")
        
        return "\n".join(srt_content)
    
    def _format_markdown(self, result: Dict) -> str:
        """Форматирование в Markdown"""
        file_name = Path(result['file']).stem
        transcription_date = datetime.fromisoformat(result['transcription_time']).strftime('%d.%m.%Y %H:%M')
        engine = result.get('engine', 'unknown')
        model = result.get('model', 'unknown')
        
        markdown = f"""# 📝 Транскрипция: {file_name}

## 📊 Информация

| Параметр | Значение |
|----------|----------|
| 📁 Файл | `{result['file']}` |
| 🔧 Движок | {engine} |
| 🤖 Модель | {model} |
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
            confidence = segment.get('confidence')
            
            if confidence is not None:
                if confidence >= 0.8:
                    confidence_icon = "🟢"
                elif confidence >= 0.6:
                    confidence_icon = "🟡"
                else:
                    confidence_icon = "🔴"
                conf_text = f"{confidence_icon} {confidence:.2f}"
            else:
                conf_text = "⚪ N/A"
            
            markdown += f"### [{start_time:.1f}s - {end_time:.1f}s] {conf_text}\n\n"
            markdown += f"> {segment['text']}\n\n"
            markdown += "---\n\n"
        
        markdown += f"""## 📄 Полный текст

{result['full_text']}

---

## 📈 Статистика

- **Средняя длительность сегмента**: {result['total_duration']/len(result['segments']):.1f} сек
"""
        
        if any(s.get('confidence') is not None for s in result['segments']):
            avg_conf = sum(s.get('confidence', 0) for s in result['segments'] if s.get('confidence') is not None) / len([s for s in result['segments'] if s.get('confidence') is not None])
            markdown += f"- **Средняя confidence**: {avg_conf:.2f}\n"
        
        markdown += f"- **Темп речи**: ~{len(result['full_text'].replace(' ', '').replace('-', '').replace('*', ''))/result['total_duration']*60:.0f} символов в минуту\n"
        markdown += f"\n---\n\n*Сгенерировано с помощью {engine} ({model}) • {transcription_date}*\n"
        
        return markdown
    
    def _seconds_to_srt_time(self, seconds: float) -> str:
        """Конвертация секунд в формат SRT времени"""
        hours = int(seconds // 3600)
        minutes = int((seconds % 3600) // 60)
        secs = int(seconds % 60)
        millisecs = int((seconds % 1) * 1000)
        return f"{hours:02d}:{minutes:02d}:{secs:02d},{millisecs:03d}"


def main():
    """Главная функция"""
    parser = argparse.ArgumentParser(description='Улучшенная транскрибация аудио')
    parser.add_argument('audio_file', help='Путь к аудиофайлу')
    parser.add_argument('-o', '--output', help='Выходной файл (по умолчанию: audio_file.json)')
    parser.add_argument('-f', '--format', choices=['json', 'txt', 'srt', 'md'], 
                       default='json', help='Формат вывода')
    parser.add_argument('-e', '--engine', 
                       choices=['whisper_cpp', 'whisper_openai', 'vosk', 'openai_api'],
                       default='whisper_openai',
                       help='Движок транскрипции (по умолчанию: whisper_openai)')
    parser.add_argument('-m', '--model', default='base', 
                       help='Название модели (для Whisper: tiny, base, small, medium, large-v3)')
    parser.add_argument('-l', '--language', default='ru', 
                       help='Язык транскрипции')
    parser.add_argument('-t', '--threads', type=int, default=8, 
                       help='Количество потоков')
    parser.add_argument('--openai-api-key', 
                       help='OpenAI API ключ (для openai_api движка)')
    parser.add_argument('--no-postprocessing', action='store_true',
                       help='Отключить постобработку')
    parser.add_argument('--output-dir', help='Директория для сохранения всех выходных файлов')
    
    args = parser.parse_args()
    
    audio_path = Path(args.audio_file)
    
    if args.output:
        output_path = Path(args.output)
    else:
        output_path = audio_path.with_suffix(f'.{args.format}')
    
    if args.output_dir:
        output_dir = Path(args.output_dir)
        output_dir.mkdir(parents=True, exist_ok=True)
        output_path = output_dir / output_path.name
    
    try:
        # Инициализация транскрибера
        transcriber = EnhancedTranscriber(
            engine=args.engine,
            model_name=args.model,
            language=args.language,
            n_threads=args.threads,
            openai_api_key=args.openai_api_key,
            use_postprocessing=not args.no_postprocessing
        )
        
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
            print(f"🔧 Движок: {result.get('engine', 'unknown')}")
            print(f"🤖 Модель: {result.get('model', 'unknown')}")
            print(f"⏱️ Длительность: {result['total_duration']:.2f} сек")
            print(f"📝 Сегментов: {len(result['segments'])}")
            print(f"🎯 Язык: {result['language']}")
        
    except Exception as e:
        logger.error(f"Ошибка: {e}", exc_info=True)
        sys.exit(1)


if __name__ == "__main__":
    main()
