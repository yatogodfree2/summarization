#!/usr/bin/env python3
"""
Генерация структурированного отчета из транскрипций с помощью Mistral-7B-Instruct через Ollama
"""

import sys
import argparse
from pathlib import Path
import json
import logging
from datetime import datetime
import requests
import time
from typing import Dict, Optional
import yaml

# Настройка логирования
logging.basicConfig(
    level=logging.INFO,
    format='%(asctime)s - %(levelname)s - %(message)s'
)
logger = logging.getLogger(__name__)

class OllamaSummarizer:
    def __init__(self, model_name='mistral', ollama_url='http://localhost:11434', config_path=None):
        """
        Инициализация Ollama клиента для суммаризации
        """
        self.model_name = model_name
        self.ollama_url = ollama_url
        self.session = requests.Session()
        
        # Загрузка конфигурации промптов
        self.config = self._load_config(config_path)
        
        # Проверяем доступность Ollama
        if not self._check_ollama_available():
            raise RuntimeError("Ollama недоступен. Убедитесь что Ollama запущен.")
        
        # Проверяем наличие модели
        if not self._check_model_available():
            logger.info(f"Модель {model_name} не найдена. Загрузка...")
            self._pull_model()
    
    def _load_config(self, config_path: Path) -> Dict:
        """Загрузка конфигурации из YAML файла"""
        if config_path is None:
            # По умолчанию ищем config/summary_prompt.yaml
            config_path = Path(__file__).parent.parent.parent / 'config' / 'summary_prompt.yaml'
        
        try:
            with open(config_path, 'r', encoding='utf-8') as f:
                config = yaml.safe_load(f)
            logger.info(f"Конфигурация загружена: {config_path}")
            return config
        except Exception as e:
            logger.error(f"Ошибка загрузки конфигурации: {e}")
            # Возвращаем конфигурацию по умолчанию
            return {
                'system_prompt': 'Ты - профессиональный бизнес-аналитик, который создает качественные структурированные отчеты из транскрипций встреч.',
                'user_prompt_template': 'Проанализируй следующую транскрипцию встречи/диалога и создай структурированный отчет в формате Markdown.\n\nТРАНСКРИПЦИЯ:\n{transcript}\n\nСоздай отчет со следующими разделами:\n\n## Основные темы обсуждения\nПеречисли ключевые темы, которые обсуждались\n\n## Ключевые выводы и решения\nВажные выводы, решения, консенсус\n\n## Цели и задачи\nПоставленные цели и задачи, если они были определены\n\n## Действия и следующие шаги\nКонкретные действия, ответственные, сроки (если упоминались)\n\n## Важные детали и цифры\nКлючевые данные, метрики, факты, цифры\n\n## Открытые вопросы\nНерешенные вопросы, требующие дальнейшего обсуждения\n\nОтвечай на русском языке. Будь лаконичным но информативным.',
                'model_settings': {
                    'temperature': 0.3,
                    'top_p': 0.9,
                    'num_predict': 3000
                }
            }
    
    def _check_ollama_available(self) -> bool:
        """Проверка доступности Ollama API"""
        try:
            response = self.session.get(f"{self.ollama_url}/api/tags", timeout=5)
            return response.status_code == 200
        except Exception as e:
            logger.error(f"Ollama недоступен: {e}")
            return False
    
    def _check_model_available(self) -> bool:
        """Проверка наличия модели"""
        try:
            response = self.session.get(f"{self.ollama_url}/api/tags", timeout=5)
            if response.status_code == 200:
                models = response.json().get('models', [])
                return any(model.get('name') == self.model_name for model in models)
            return False
        except Exception:
            return False
    
    def _pull_model(self):
        """Загрузка модели"""
        logger.info(f"Загрузка модели {self.model_name}...")
        try:
            # Используем subprocess для вызова ollama pull
            import subprocess
            result = subprocess.run(
                ['ollama', 'pull', self.model_name],
                capture_output=True,
                text=True,
                timeout=300
            )
            
            if result.returncode == 0:
                logger.info(f"Модель {self.model_name} успешно загружена")
            else:
                raise RuntimeError(f"Ошибка загрузки модели: {result.stderr}")
        except subprocess.TimeoutExpired:
            raise RuntimeError(f"Превышено время загрузки модели {self.model_name}")
        except Exception as e:
            raise RuntimeError(f"Не удалось загрузить модель {self.model_name}: {e}")
    
    def _generate_with_ollama(self, prompt: str, system_prompt: str = None) -> str:
        """Генерация текста через Ollama API"""
        messages = []
        
        if system_prompt:
            messages.append({
                'role': 'system',
                'content': system_prompt
            })
        
        messages.append({
            'role': 'user',
            'content': prompt
        })
        
        payload = {
            'model': self.model_name,
            'messages': messages,
            'stream': False,
            'options': self.config.get('model_settings', {
                'temperature': 0.3,
                'top_p': 0.9,
                'num_predict': 3000
            })
        }
        
        try:
            response = self.session.post(
                f"{self.ollama_url}/api/chat",
                json=payload,
                timeout=120
            )
            
            if response.status_code == 200:
                result = response.json()
                return result['message']['content'].strip()
            else:
                raise RuntimeError(f"Ollama API error: {response.status_code} - {response.text}")
        
        except Exception as e:
            raise RuntimeError(f"Ошибка генерации: {e}")
    
    def read_transcript(self, transcript_path: Path) -> str:
        """Чтение MD файла транскрипции"""
        try:
            with open(transcript_path, 'r', encoding='utf-8') as f:
                content = f.read()
            logger.info(f"Транскрипция загружена: {transcript_path}")
            return content
        except Exception as e:
            raise RuntimeError(f"Ошибка чтения файла {transcript_path}: {e}")
    
    def create_structured_report_prompt(self, transcript: str) -> str:
        """Создание промпта для структурированного отчета"""
        template = self.config.get('user_prompt_template', 
            'Проанализируй следующую транскрипцию встречи/диалога и создай структурированный отчет в формате Markdown.\n\nТРАНСКРИПЦИЯ:\n{transcript}\n\nСоздай отчет со следующими разделами:\n\n## Основные темы обсуждения\nПеречисли ключевые темы, которые обсуждались\n\n## Ключевые выводы и решения\nВажные выводы, решения, консенсус\n\n## Цели и задачи\nПоставленные цели и задачи, если они были определены\n\n## Действия и следующие шаги\nКонкретные действия, ответственные, сроки (если упоминались)\n\n## Важные детали и цифры\nКлючевые данные, метрики, факты, цифры\n\n## Открытые вопросы\nНерешенные вопросы, требующие дальнейшего обсуждения\n\nОтвечай на русском языке. Будь лаконичным но информативным.')
        
        return template.format(transcript=transcript)
    
    def generate_structured_report(self, transcript: str) -> Dict:
        """Генерация структурированного отчета из транскрипции"""
        
        system_prompt = self.config.get('system_prompt', 
            'Ты - профессиональный бизнес-аналитик, который создает качественные структурированные отчеты из транскрипций встреч.\nТвоя задача - извлекать самую важную информацию, структурировать ее по разделам и представлять в понятном виде.\nОтвечай на русском языке, даже если транскрипция на другом языке.')
        
        prompt = self.create_structured_report_prompt(transcript)
        
        logger.info("Генерация структурированного отчета...")
        start_time = time.time()
        
        try:
            report_text = self._generate_with_ollama(prompt, system_prompt)
            generation_time = time.time() - start_time
            
            result = {
                'structured_report': report_text,
                'type': 'structured_report',
                'generated_at': datetime.now().isoformat(),
                'generation_time_seconds': round(generation_time, 2),
                'model': self.model_name,
                'transcript_length': len(transcript)
            }
            
            logger.info(f"Отчет сгенерирован за {generation_time:.2f} сек")
            return result
            
        except Exception as e:
            logger.error(f"Ошибка генерации отчета: {e}")
            raise
    
    def save_structured_report(self, report_data: Dict, output_path: Path):
        """Сохранение структурированного отчета в Markdown файл"""
        
        try:
            markdown_content = f"""# Структурированный отчет - {report_data['generated_at'][:19].replace('T', ' ')}

{report_data['structured_report']}

---
**Сгенерировано с помощью:** {report_data['model']}  
**Время генерации:** {report_data['generation_time_seconds']}s  
**Длина транскрипции:** {report_data['transcript_length']} символов  
**Дата создания:** {report_data['generated_at'][:19].replace('T', ' ')}
"""
            with open(output_path, 'w', encoding='utf-8') as f:
                f.write(markdown_content)
            
            logger.info(f"Структурированный отчет сохранен: {output_path}")
            
        except Exception as e:
            raise RuntimeError(f"Ошибка сохранения файла {output_path}: {e}")

def main():
    """Главная функция"""
    parser = argparse.ArgumentParser(description='Генерация структурированного отчета из транскрипции')
    parser.add_argument('transcript_file', help='Путь к MD файлу транскрипции')
    parser.add_argument('-o', '--output', help='Выходной файл (по умолчанию: transcript_file.report.md)')
    parser.add_argument('-m', '--model', default='mistral', 
                       help='Ollama модель (mistral, llama2, codellama и т.д.)')
    parser.add_argument('--ollama-url', default='http://localhost:11434', 
                       help='Ollama API URL')
    parser.add_argument('--config', help='Путь к YAML файлу конфигурации промптов')
    parser.add_argument('--output-dir', help='Директория для сохранения всех выходных файлов')
    
    args = parser.parse_args()
    
    # Путь к файлу транскрипции
    transcript_path = Path(args.transcript_file)
    if not transcript_path.exists():
        logger.error(f"Файл не найден: {transcript_path}")
        sys.exit(1)
    
    # Выходной файл и директория
    if args.output:
        output_path = Path(args.output)
    else:
        output_path = transcript_path.with_suffix('.report.md')
    
    # Если указана output директория, создаем ее и перемещаем выходной файл
    if args.output_dir:
        output_dir = Path(args.output_dir)
        output_dir.mkdir(parents=True, exist_ok=True)
        output_path = output_dir / output_path.name
    
    try:
        # Инициализация суммаризатора
        config_path = Path(args.config) if args.config else None
        summarizer = OllamaSummarizer(args.model, args.ollama_url, config_path)
        
        # Чтение транскрипции
        transcript = summarizer.read_transcript(transcript_path)
        
        # Генерация структурированного отчета
        report_data = summarizer.generate_structured_report(transcript)
        
        # Сохранение результата
        summarizer.save_structured_report(report_data, output_path)
        
        # Вывод информации
        print(f"✅ Структурированный отчет сгенерирован!")
        print(f"📁 Файл: {output_path}")
        print(f"⏱️ Время генерации: {report_data['generation_time_seconds']} сек")
        print(f"🤖 Модель: {report_data['model']}")
        
    except Exception as e:
        logger.error(f"Ошибка: {e}")
        sys.exit(1)

if __name__ == "__main__":
    main()