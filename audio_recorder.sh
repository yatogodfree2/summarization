#!/bin/bash

# Audio Recorder Pro - Universal Audio Recording Script
# Author: AI Audio Summarizer Project
# Version: 1.0

SCRIPT_NAME="audio_recorder"
SCRIPT_DIR="/home/yatogodfree/Projects/summarization/build"
DEFAULT_DEVICE="8"
DEFAULT_DURATION="10"
DEFAULT_FORMAT="mono16k"
DEFAULT_INPUT_DEVICE=""
DEFAULT_OUTPUT_DEVICE=""

# Duplex recording executable
DUPLEX_EXECUTABLE="$SCRIPT_DIR/duplex_audio_capture"
MIXER_EXECUTABLE="$SCRIPT_DIR/audio_mixer_example"

# Colors for output (disabled for better compatibility)
RED=''
GREEN=''
YELLOW=''
BLUE=''
PURPLE=''
CYAN=''
NC='' # No Color

# Variables
device=""
duration=""
output=""
format=""
show_help=false
show_devices=false
verbose=false
list_only=false
setup_audio=false
cleanup_audio=false
transcript_only=false
no_processing=false
duplex_mode=false
input_device=""
output_device=""
input_file=""
output_file=""
mixed_file=""
input_format=""
output_format=""
enable_mixer=false

# Function to print colored output
print_color() {
    echo "${2}${1}${NC}"
}

print_header() {
    echo "=========================================="
    echo "     Audio Recorder Pro"
    echo "=========================================="
    echo ""
}

print_success() {
    print_color "[OK] $1" "$GREEN"
}

print_error() {
    print_color "[ERROR] $1" "$RED"
}

print_warning() {
    print_color "[WARNING] $1" "$YELLOW"
}

print_info() {
    print_color "[INFO] $1" "$BLUE"
}

# Help function
show_help() {
    cat << EOF
==========================================
     Audio Recorder Pro - Универсальный скрипт записи аудио
==========================================

ИСПОЛЬЗОВАНИЕ:
    $SCRIPT_NAME [OPTIONS]  - Одиночная запись
    $SCRIPT_NAME --duplex [DUPLEX_OPTIONS]  - Дуплекс запись (вход + выход)

ОПЦИИ ОДИНОЧНОЙ ЗАПИСИ:
    -d, --device NUMBER        Номер устройства записи (обязательный)
    -t, --time SECONDS         Длительность записи в секундах (0 = ручная остановка)
    -o, --output FILENAME      Имя выходного файла (обязательный)
    -f, --format FORMAT         Формат аудио:
                               mono16k (по умолчанию) - 16kHz моно
                               stereo44k - 44.1kHz стерео
    -l, --list                 Показать доступные устройства и выйти
    -s, --setup                Настроить PulseAudio для записи системного аудио
    -c, --cleanup              Очистить висячие процессы audio_capture
    --transcript-only          Только транскрипция, без структурированного отчета
    --no-processing           Только запись, без обработки
    -v, --verbose              Подробный вывод
    -h, --help                 Показать эту справку

ОПЦИИ ДУПЛЕКС ЗАПИСИ:
    --duplex                   Включить режим дуплекс записи
    -i, --input-device NUM     Номер входного устройства (микрофон)
    -o, --output-device NUM    Номер выходного устройства (колонки/наушники)
    --input-file FILE          Файл для записи входного аудио
    --output-file FILE         Файл для записи выходного аудио
    --mixed-file FILE          Файл для записи смешанного стерео аудио
    --input-format FORMAT      Формат входного аудио (mono16k, stereo44k)
    --output-format FORMAT     Формат выходного аудио (mono16k, stereo44k)
    --disable-input            Отключить запись входного аудио
    --disable-output           Отключить запись выходного аудио
    --enable-mixer             Включить микшер для создания стерео выхода
    -t, --time SECONDS         Длительность записи в секундах (0 = ручная остановка)
    -v, --verbose              Подробный вывод

ПРИМЕРЫ:
    # Одиночная запись 10 секунд с Bluetooth-устройства
    $SCRIPT_NAME -d 8 -t 10 -o bluetooth_test.wav

    # Дуплекс запись с микрофона и системного вывода
    $SCRIPT_NAME --duplex -i 1 -o 8 --input-file mic.wav --output-file speakers.wav

    # Дуплекс запись с микшером для создания стерео выхода
    $SCRIPT_NAME --duplex -i 2 -o 5 --input-file mic.wav --output-file speakers.wav --mixed-file mixed_stereo.wav --enable-mixer

    # Дуплекс запись 30 секунд с разными форматами и микшером
    $SCRIPT_NAME --duplex -i 2 -o 5 -t 30 --input-file mic_30s.wav --output-file speakers_30s.wav --mixed-file mixed_30s.wav --enable-mixer --input-format mono16k --output-format stereo44k

    # Только запись микрофона, без обработки
    $SCRIPT_NAME -d 2 -t 60 -o recording.wav --no-processing

    # Показать все доступные устройства
    $SCRIPT_NAME --list
    
    # Настроить PulseAudio для записи системного аудио
    $SCRIPT_NAME --setup
    
    # Очистить висячие процессы
    $SCRIPT_NAME --cleanup
    
ФОРМАТЫ:
    mono16k   - 16kHz, моно (оптимально для речи)
    stereo44k - 44.1kHz, стерео (высокое качество)

EOF
}

# Function to setup PulseAudio
setup_pulseaudio() {
    print_header
    print_info "Настройка PulseAudio для записи системного аудио..."
    echo ""
    
    # Wait for pavucontrol to be ready
    sleep 2
    
    # Set default sink to built-in audio (for better compatibility)
    print_info "Установка встроенной аудио карты по умолчанию..."
    pactl set-default-sink alsa_output.pci-0000_08_00.6.analog-stereo
    
    # Increase volume to 100%
    print_info "Установка громкости 100%..."
    pactl set-sink-volume alsa_output.pci-0000_08_00.6.analog-stereo 100%
    pactl set-sink-mute alsa_output.pci-0000_08_00.6.analog-stereo 0
    
    echo ""
    print_success "Настройка завершена!"
    echo ""
    print_info "Теперь в pavucontrol:"
    echo "   1. Перейдите на вкладку Recording"
    echo "   2. Найдите AudioSummarizer"
    echo "   3. Выберите 'Monitor of Ryzen HD Audio Controller'"
    echo ""
    print_success "Готово к записи системного аудио!"
}

# Function to cleanup processes
cleanup_processes() {
    print_header
    print_info "Очистка старых процессов audio_capture..."
    echo ""
    
    # Find and kill all audio_capture processes
    pkill -f audio_capture
    
    # Wait for completion
    sleep 1
    
    # Check if processes are killed
    if pgrep -f audio_capture > /dev/null; then
        print_warning "Некоторые процессы всё ещё висят, принудительное завершение..."
        pkill -9 -f audio_capture
    fi
    
    print_success "Очистка завершена!"
    echo ""
    print_info "Теперь можно запускать новую запись:"
}

# Function to show available devices
show_available_devices() {
    print_header
    print_info "Получение списка доступных устройств..."
    echo ""
    
    if [ ! -f "$SCRIPT_DIR/audio_capture" ]; then
        print_error "Приложение audio_capture не найдено в $SCRIPT_DIR"
        print_info "Сначала соберите проект: cd /home/yatogodfree/Projects/summarization/build && make"
        exit 1
    fi
    
    cd "$SCRIPT_DIR"
    ./audio_capture --list
    echo ""
}

# Function to validate duplex parameters
validate_duplex_params() {
    local errors=0
    
    # Check if duplex executable exists
    if [ ! -f "$DUPLEX_EXECUTABLE" ]; then
        print_error "Duplex executable не найден в $DUPLEX_EXECUTABLE"
        print_info "Сначала соберите проект: cd /home/yatogodfree/Projects/summarization/build && make"
        errors=$((errors + 1))
    fi
    
    # Check if mixer executable exists when mixer is enabled
    if [ "$enable_mixer" = true ] && [ ! -f "$MIXER_EXECUTABLE" ]; then
        print_error "Mixer executable не найден в $MIXER_EXECUTABLE"
        print_info "Сначала соберите проект: cd /home/yatogodfree/Projects/summarization/build && make"
        errors=$((errors + 1))
    fi
    
    # Check if at least one device is specified
    if [ -z "$input_device" ] && [ -z "$output_device" ]; then
        print_error "Не указано ни одно устройство. Используйте -i для входного или -o для выходного устройства"
        errors=$((errors + 1))
    fi
    
    # Validate mixed file if mixer is enabled
    if [ "$enable_mixer" = true ] && [ -z "$mixed_file" ]; then
        print_error "Для работы микшера укажите смешанный файл через --mixed-file"
        errors=$((errors + 1))
    fi
    
    # Validate input device
    if [ -n "$input_device" ]; then
        if ! [[ "$input_device" =~ ^[0-9]+$ ]] || [ "$input_device" -lt 1 ] || [ "$input_device" -gt 9 ]; then
            print_error "Номер входного устройства должен быть от 1 до 9"
            errors=$((errors + 1))
        fi
        
        if [ -z "$input_file" ]; then
            print_error "Для записи входного аудио укажите файл через --input-file"
            errors=$((errors + 1))
        fi
    fi
    
    # Validate output device
    if [ -n "$output_device" ]; then
        if ! [[ "$output_device" =~ ^[0-9]+$ ]] || [ "$output_device" -lt 1 ] || [ "$output_device" -gt 9 ]; then
            print_error "Номер выходного устройства должен быть от 1 до 9"
            errors=$((errors + 1))
        fi
        
        if [ -z "$output_file" ]; then
            print_error "Для записи выходного аудио укажите файл через --output-file"
            errors=$((errors + 1))
        fi
    fi
    
    # Validate formats
    if [ -n "$input_format" ]; then
        if [ "$input_format" != "mono16k" ] && [ "$input_format" != "stereo44k" ]; then
            print_error "Неверный формат входного аудио. Используйте mono16k или stereo44k"
            errors=$((errors + 1))
        fi
    fi
    
    if [ -n "$output_format" ]; then
        if [ "$output_format" != "mono16k" ] && [ "$output_format" != "stereo44k" ]; then
            print_error "Неверный формат выходного аудио. Используйте mono16k или stereo44k"
            errors=$((errors + 1))
        fi
    fi
    
    return $errors
}

# Function to build duplex command
build_duplex_command() {
    local cmd="$DUPLEX_EXECUTABLE"
    
    # Add input device and file
    if [ -n "$input_device" ]; then
        cmd="$cmd -i $input_device"
        cmd="$cmd --input-file $input_file"
        
        if [ -n "$input_format" ]; then
            cmd="$cmd --input-format $input_format"
        fi
    else
        cmd="$cmd --disable-input"
    fi
    
    # Add output device and file
    if [ -n "$output_device" ]; then
        cmd="$cmd -o $output_device"
        cmd="$cmd --output-file $output_file"
        
        if [ -n "$output_format" ]; then
            cmd="$cmd --output-format $output_format"
        fi
    else
        cmd="$cmd --disable-output"
    fi
    
    # Add mixer settings
    if [ "$enable_mixer" = true ]; then
        cmd="$cmd --enable-mixer"
        cmd="$cmd --mixed-file $mixed_file"
    fi
    
    # Add duration
    if [ -n "$duration" ]; then
        cmd="$cmd -t $duration"
    fi
    
    # Add verbose
    if [ "$verbose" = true ]; then
        cmd="$cmd -v"
    fi
    
    echo "$cmd"
}

# Function to execute duplex recording
execute_duplex_recording() {
    local cmd=$(build_duplex_command)
    
    print_header
    print_info "Параметры дуплекс записи:"
    if [ -n "$input_device" ]; then
        echo "  Входное устройство: $input_device"
        echo "  Входной файл: $input_file"
        echo "  Формат входа: ${input_format:-mono16k (по умолчанию)}"
    else
        echo "  Входная запись: отключена"
    fi
    
    if [ -n "$output_device" ]; then
        echo "  Выходное устройство: $output_device"
        echo "  Выходной файл: $output_file"
        echo "  Формат выхода: ${output_format:-mono16k (по умолчанию)}"
    else
        echo "  Выходная запись: отключена"
    fi
    
    if [ "$enable_mixer" = true ]; then
        echo "  Микшер: включен"
        echo "  Смешанный файл: $mixed_file"
        echo "  Выходной формат: стерео с идентичными каналами"
    else
        echo "  Микшер: отключен"
    fi
    
    if [ "$duration" = "0" ]; then
        echo "  Длительность: Ручная остановка (Ctrl+C)"
        print_warning "Запись начнется через 3 секунды. Нажмите Ctrl+C для остановки."
        sleep 3
        print_success "Начинаю дуплекс запись..."
        
        # Execute in foreground for manual control
        $cmd
        
    else
        echo "  Длительность: ${duration} секунд"
        print_info "Запись начнется через 3 секунды..."
        sleep 3
        print_success "Начинаю дуплекс запись на $duration секунд..."
        
        # Execute with timeout
        timeout "${duration}s" $cmd
        
        if [ $? -eq 124 ]; then
            print_success "Запись завершена по таймеру ($duration секунд)"
        else
            print_warning "Запись завершена досрочно"
        fi
    fi
    
    # Check if files were created
    local files_created=0
    
    if [ -n "$input_file" ] && [ -f "$input_file" ]; then
        local file_size=$(du -h "$input_file" | cut -f1)
        local file_duration=$(ffprobe -v quiet -show_entries format=duration -of csv=p=0 "$input_file" 2>/dev/null | cut -d. -f1)
        print_success "Входной файл создан: $input_file"
        print_info "Размер: $file_size, Длительность: ${file_duration:-неизвестно} секунд"
        files_created=$((files_created + 1))
    elif [ -n "$input_file" ]; then
        print_warning "Входной файл не создан: $input_file"
    fi
    
    if [ -n "$output_file" ] && [ -f "$output_file" ]; then
        local file_size=$(du -h "$output_file" | cut -f1)
        local file_duration=$(ffprobe -v quiet -show_entries format=duration -of csv=p=0 "$output_file" 2>/dev/null | cut -d. -f1)
        print_success "Выходной файл создан: $output_file"
        print_info "Размер: $file_size, Длительность: ${file_duration:-неизвестно} секунд"
        files_created=$((files_created + 1))
    elif [ -n "$output_file" ]; then
        print_warning "Выходной файл не создан: $output_file"
    fi
    
    if [ -n "$mixed_file" ] && [ -f "$mixed_file" ]; then
        local file_size=$(du -h "$mixed_file" | cut -f1)
        local file_duration=$(ffprobe -v quiet -show_entries format=duration -of csv=p=0 "$mixed_file" 2>/dev/null | cut -d. -f1)
        print_success "Смешанный стерео файл создан: $mixed_file"
        print_info "Размер: $file_size, Длительность: ${file_duration:-неизвестно} секунд"
        print_info "Формат: стерео с идентичными Left/Right каналами"
        files_created=$((files_created + 1))
    elif [ -n "$mixed_file" ]; then
        print_warning "Смешанный файл не создан: $mixed_file"
    fi
    
    if [ $files_created -gt 0 ]; then
        print_success "Дуплекс запись завершена успешно!"
        
        # Запуск обработки аудио - только смешанного файла, если микшер включен
        if [ "$no_processing" = false ]; then
            if [ "$enable_mixer" = true ] && [ -n "$mixed_file" ] && [ -f "$mixed_file" ]; then
                print_info "Запускаю обработку смешанного стерео аудио (только mixed file)..."
                if [ "$transcript_only" = true ]; then
                    python3 /home/yatogodfree/Projects/summarization/python/src/transcribe_audio.py "$mixed_file" -f md
                else
                    python3 /home/yatogodfree/Projects/summarization/python/src/audio_processor.py "$mixed_file"
                fi
                print_success "Смешанный стерео файл обработан!"
                
                # Удаляем исходные .wav файлы после успешной обработки
                print_info "Удаление исходных .wav файлов..."
                cleanup_audio_files=true
                
            elif [ "$enable_mixer" != true ]; then
                # Если микшер отключен, обрабатываем входной и выходной файлы как обычно
                cleanup_audio_files=false
                if [ -n "$input_file" ] && [ -f "$input_file" ]; then
                    print_info "Запускаю обработку входного аудио..."
                    if [ "$transcript_only" = true ]; then
                        python3 /home/yatogodfree/Projects/summarization/python/src/transcribe_audio.py "$input_file" -f md
                    else
                        python3 /home/yatogodfree/Projects/summarization/python/src/audio_processor.py "$input_file"
                    fi
                fi
                
                if [ -n "$output_file" ] && [ -f "$output_file" ]; then
                    print_info "Запускаю обработку выходного аудио..."
                    if [ "$transcript_only" = true ]; then
                        python3 /home/yatogodfree/Projects/summarization/python/src/transcribe_audio.py "$output_file" -f md
                    else
                        python3 /home/yatogodfree/Projects/summarization/python/src/audio_processor.py "$output_file"
                    fi
                fi
            else
                print_info "Микшер включен, но смешанный файл не найден. Обработка пропущена."
                cleanup_audio_files=false
            fi
            
            # Удаление исходных .wav файлов после обработки
            if [ "$cleanup_audio_files" = true ]; then
                print_info "Очистка исходных аудиофайлов..."
                
                # Удаляем входной файл
                if [ -n "$input_file" ] && [ -f "$input_file" ]; then
                    rm "$input_file"
                    print_success "Удален: $input_file"
                fi
                
                # Удаляем выходной файл
                if [ -n "$output_file" ] && [ -f "$output_file" ]; then
                    rm "$output_file"
                    print_success "Удален: $output_file"
                fi
                
                # Удаляем смешанный файл (только если обработка прошла успешно)
                if [ -n "$mixed_file" ] && [ -f "$mixed_file" ]; then
                    # Проверяем, что output директория содержит обработанные файлы
                    mixed_basename=$(basename "$mixed_file" .wav)
                    output_dir="output/$mixed_basename"
                    
                    if [ -d "$output_dir" ] && [ -f "$output_dir/$mixed_basename.md" ]; then
                        rm "$mixed_file"
                        print_success "Удален: $mixed_file"
                        print_info "Обработанные файлы остаются в: $output_dir/"
                    else
                        print_warning "Смешанный файл сохранен (обработанные файлы не найдены в output)"
                    fi
                fi
                
                print_success "Очистка завершена! Остались только файлы в папке output/"
            fi
        fi
    else
        print_error "Файлы не были созданы. Проверьте параметры и права доступа."
    fi
}
validate_params() {
    local errors=0
    
    # Check if device is provided and valid
    if [ -z "$device" ]; then
        print_error "Устройство не указано. Используйте -d или --device"
        errors=$((errors + 1))
    elif ! [[ "$device" =~ ^[0-9]+$ ]] || [ "$device" -lt 1 ] || [ "$device" -gt 9 ]; then
        print_error "Номер устройства должен быть от 1 до 9"
        errors=$((errors + 1))
    fi
    
    # Check if output is provided
    if [ -z "$output" ]; then
        print_error "Имя выходного файла не указано. Используйте -o или --output"
        errors=$((errors + 1))
    elif [[ ! "$output" =~ \.wav$ ]]; then
        print_warning "Рекомендуется использовать расширение .wav для файла"
    fi
    
    # Check if duration is valid
    if [ -n "$duration" ]; then
        if ! [[ "$duration" =~ ^[0-9]+$ ]]; then
            print_error "Длительность должна быть числом (0 для ручной остановки)"
            errors=$((errors + 1))
        fi
    fi
    
    # Check if format is valid
    if [ -n "$format" ]; then
        if [ "$format" != "mono16k" ] && [ "$format" != "stereo44k" ]; then
            print_error "Неверный формат. Используйте mono16k или stereo44k"
            errors=$((errors + 1))
        fi
    fi
    
    # Check if audio_capture exists
    if [ ! -f "$SCRIPT_DIR/audio_capture" ]; then
        print_error "Приложение audio_capture не найдено в $SCRIPT_DIR"
        print_info "Сначала соберите проект: cd /home/yatogodfree/Projects/summarization/cpp && make"
        errors=$((errors + 1))
    fi
    
    return $errors
}

# Function to build command
build_command() {
    local cmd="$SCRIPT_DIR/audio_capture"
    
    # Add device
    cmd="$cmd -s $device"
    
    # Add format if specified
    if [ -n "$format" ]; then
        if [ "$format" = "stereo44k" ]; then
            cmd="$cmd -f stereo44k"
        else
            cmd="$cmd -f mono16k"
        fi
    fi
    
    # Add output file
    cmd="$cmd -o $output"
    
    echo "$cmd"
}

# Function to execute recording
execute_recording() {
    local cmd=$(build_command)
    
    print_header
    print_info "Параметры записи:"
    echo "  Устройство: $device"
    echo "  Выходной файл: $output"
    echo "  Формат: ${format:-mono16k (по умолчанию)}"
    
    if [ "$duration" = "0" ]; then
        echo "  Длительность: Ручная остановка (Ctrl+C)"
        print_warning "Запись начнется через 3 секунды. Нажмите Ctrl+C для остановки."
        sleep 3
        print_success "Начинаю запись..."
        
        # Execute in foreground for manual control
        cd "$SCRIPT_DIR"
        $cmd
        
    else
        echo "  Длительность: ${duration} секунд"
        print_info "Запись начнется через 3 секунды..."
        sleep 3
        print_success "Начинаю запись на $duration секунд..."
        
        # Execute with timeout
        cd "$SCRIPT_DIR"
        timeout "${duration}s" $cmd
        
        if [ $? -eq 124 ]; then
            print_success "Запись завершена по таймеру ($duration секунд)"
        else
            print_warning "Запись завершена досрочно"
        fi
    fi
    
    # Check if file was created
    if [ -f "$output" ]; then
        local file_size=$(du -h "$output" | cut -f1)
        local file_duration=$(ffprobe -v quiet -show_entries format=duration -of csv=p=0 "$output" 2>/dev/null | cut -d. -f1)
        
        print_success "Запись завершена успешно!"
        print_info "Файл: $output"
        print_info "Размер: $file_size"
        print_info "Длительность: ${file_duration:-неизвестно} секунд"
        
        # Запуск обработки аудио
        if [ "$no_processing" = true ]; then
            print_info "Пропуск обработки (указан --no-processing)"
        elif [ "$transcript_only" = true ]; then
            print_info "Запускаю только транскрипцию..."
            python3 /home/yatogodfree/Projects/summarization/python/src/transcribe_audio.py "$output" -f md
            
            if [ $? -eq 0 ]; then
                print_success "Транскрипция завершена!"
                print_info "Markdown файл создан: ${output%.wav}.md"
                
                # Удаляем исходный .wav файл после успешной транскрипции
                if [ -f "${output%.wav}.md" ]; then
                    rm "$output"
                    print_success "Удален исходный файл: $output"
                    print_info "Остался только файл: ${output%.wav}.md"
                fi
            else
                print_warning "Ошибка при транскрипции"
            fi
        else
            print_info "Запускаю полную обработку аудио: транскрипция + структурированный отчет..."
            python3 /home/yatogodfree/Projects/summarization/python/src/audio_processor.py "$output"
            
            if [ $? -eq 0 ]; then
                print_success "Обработка завершена!"
                
                # Проверяем наличие файлов в output директории
                output_basename=$(basename "$output" .wav)
                output_dir="output/$output_basename"
                
                if [ -d "$output_dir" ] && [ -f "$output_dir/$output_basename.md" ]; then
                    print_info "Транскрипция: $output_dir/$output_basename.md"
                    print_info "Структурированный отчет: $output_dir/$output_basename.report.md"
                    
                    # Удаляем исходный .wav файл после успешной обработки
                    rm "$output"
                    print_success "Удален исходный файл: $output"
                    print_info "Обработанные файлы остаются в: $output_dir/"
                else
                    print_info "Транскрипция: ${output%.wav}.md"
                    print_info "Структурированный отчет: ${output%.wav}.report.md"
                    
                    # Если файлы созданы в корне, удаляем исходный .wav
                    if [ -f "${output%.wav}.md" ] && [ -f "${output%.wav}.report.md" ]; then
                        rm "$output"
                        print_success "Удален исходный файл: $output"
                    fi
                fi
            else
                print_warning "Ошибка при обработке аудио"
            fi
        fi
    else
        print_error "Файл не был создан. Проверьте параметры и права доступа."
    fi
}

# Parse command line arguments
while [[ $# -gt 0 ]]; do
    case $1 in
        # Duplex mode flag
        --duplex)
            duplex_mode=true
            shift
            ;;
        # Duplex specific options
        -i|--input-device)
            input_device="$2"
            shift 2
            ;;
        --input-file)
            input_file="$2"
            shift 2
            ;;
        --input-format)
            input_format="$2"
            shift 2
            ;;
        --output-device)
            output_device="$2"
            shift 2
            ;;
        --output-file)
            output_file="$2"
            shift 2
            ;;
        --output-format)
            output_format="$2"
            shift 2
            ;;
        --disable-input)
            input_device=""  # Effectively disable input
            shift
            ;;
        --disable-output)
            output_device=""  # Effectively disable output
            shift
            ;;
        --mixed-file)
            mixed_file="$2"
            shift 2
            ;;
        --enable-mixer)
            enable_mixer=true
            shift
            ;;
        # Single recording options
        -d|--device)
            device="$2"
            shift 2
            ;;
        -t|--time)
            duration="$2"
            shift 2
            ;;
        # Handle -o differently based on mode
        -o|--output)
            if [ "$duplex_mode" = true ]; then
                output_device="$2"
            else
                output="$2"
            fi
            shift 2
            ;;
        -f|--format)
            format="$2"
            shift 2
            ;;
        -l|--list)
            show_devices=true
            shift
            ;;
        -s|--setup)
            setup_audio=true
            shift
            ;;
        -c|--cleanup)
            cleanup_audio=true
            shift
            ;;
        -v|--verbose)
            verbose=true
            shift
            ;;
        --transcript-only)
            transcript_only=true
            shift
            ;;
        --no-processing)
            no_processing=true
            shift
            ;;
        -h|--help)
            show_help=true
            shift
            ;;
        *)
            print_error "Неизвестный параметр: $1"
            print_info "Используйте --help для справки"
            exit 1
            ;;
    esac
done

# Main execution logic
main() {
    # Show help if requested
    if [ "$show_help" = true ]; then
        show_help
        exit 0
    fi
    
    # Setup audio if requested
    if [ "$setup_audio" = true ]; then
        setup_pulseaudio
        exit 0
    fi
    
    # Cleanup processes if requested
    if [ "$cleanup_audio" = true ]; then
        cleanup_processes
        exit 0
    fi
    
    # Show devices if requested
    if [ "$show_devices" = true ]; then
        show_available_devices
        exit 0
    fi
    
    # Check if duplex mode is enabled
    if [ "$duplex_mode" = true ]; then
        # Validate duplex parameters
        if ! validate_duplex_params; then
            echo ""
            print_info "Используйте --help для подробной справки"
            exit 1
        fi
        
        # Execute duplex recording
        execute_duplex_recording
        exit 0
    fi
    
    # Single recording mode (existing logic)
    # Validate parameters
    if ! validate_params; then
        echo ""
        print_info "Используйте --help для подробной справки"
        exit 1
    fi
    
    # Execute recording
    execute_recording
}

# Run main function
main
