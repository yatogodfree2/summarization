#include "duplex_audio_capture.h"
#include <iostream>
#include <signal.h>
#include <unistd.h>
#include <cstring>
#include <thread>
#include <chrono>

// Глобальные переменные для обработки сигналов
std::unique_ptr<DuplexAudioCapture> g_capture;
std::atomic<bool> g_running(true);
std::atomic<bool> g_should_stop(false);

void signalHandler(int signal) {
    std::cout << "\nReceived signal " << signal << ", stopping capture..." << std::endl;
    g_running = false;
    g_should_stop = true;
    // НЕ вызываем stopCapture() здесь - это может вызвать deadlock
}

void printUsage(const char* program_name) {
    std::cout << "Usage: " << program_name << " [OPTIONS]" << std::endl;
    std::cout << std::endl;
    std::cout << "OPTIONS:" << std::endl;
    std::cout << "  -h, --help                    Show this help message" << std::endl;
    std::cout << "  -l, --list                    List available audio devices" << std::endl;
    std::cout << "  -i, --input-device NUM        Input device number (microphone)" << std::endl;
    std::cout << "  -o, --output-device NUM       Output device number (speakers/headphones)" << std::endl;
    std::cout << "  --input-file FILE             Input output WAV file" << std::endl;
    std::cout << "  --output-file FILE            Output output WAV file" << std::endl;
    std::cout << "  --input-format FORMAT         Input audio format (mono16k, stereo44k)" << std::endl;
    std::cout << "  --output-format FORMAT        Output audio format (mono16k, stereo44k)" << std::endl;
    std::cout << "  --disable-input               Disable input recording" << std::endl;
    std::cout << "  --disable-output              Disable output recording" << std::endl;
    std::cout << "  --enable-mixer                Enable audio mixer for stereo output" << std::endl;
    std::cout << "  --mixed-file FILE             Mixed stereo WAV file" << std::endl;
    std::cout << "  -t, --time SECONDS            Recording duration (0 = manual stop)" << std::endl;
    std::cout << "  -v, --verbose                 Verbose output" << std::endl;
    std::cout << std::endl;
    std::cout << "EXAMPLES:" << std::endl;
    std::cout << "  " << program_name << " -i 1 -o 2 --input-file mic.wav --output-file speakers.wav" << std::endl;
    std::cout << "  " << program_name << " -i 1 -o 2 -t 30 --input-file mic_30s.wav --output-file speakers_30s.wav" << std::endl;
    std::cout << "  " << program_name << " -i 1 -o 2 --input-file mic.wav --output-file speakers.wav --enable-mixer --mixed-file mixed_stereo.wav" << std::endl;
    std::cout << "  " << program_name << " --list" << std::endl;
    std::cout << std::endl;
    std::cout << "FORMATS:" << std::endl;
    std::cout << "  mono16k   - 16kHz mono (optimal for speech)" << std::endl;
    std::cout << "  stereo44k - 44.1kHz stereo (high quality)" << std::endl;
}

AudioFormat parseFormat(const std::string& format_str) {
    if (format_str == "mono16k") {
        return AudioFormat::MONO_16K;
    } else if (format_str == "stereo44k") {
        return AudioFormat::STEREO_44K;
    } else {
        throw std::invalid_argument("Invalid format: " + format_str);
    }
}

void printDevices(DuplexAudioCapture& capture) {
    std::cout << "Available Audio Devices:" << std::endl;
    std::cout << std::endl;
    
    auto input_devices = capture.getAvailableInputDevices();
    auto output_devices = capture.getAvailableOutputDevices();
    
    std::cout << "Input Devices (Microphones):" << std::endl;
    for (size_t i = 0; i < input_devices.size(); ++i) {
        std::cout << "  " << (i + 1) << ". " << input_devices[i] << std::endl;
    }
    
    std::cout << std::endl;
    std::cout << "Output Devices (Speakers/Headphones for monitoring):" << std::endl;
    for (size_t i = 0; i < output_devices.size(); ++i) {
        std::cout << "  " << (i + 1) << ". " << output_devices[i] << std::endl;
    }
    
    std::cout << std::endl;
    std::cout << "Note: For output recording, you may need to select a 'Monitor' device" << std::endl;
    std::cout << "      to capture system audio output." << std::endl;
}

void printStats(DuplexAudioCapture& capture, bool verbose = false) {
    auto stats = capture.getStats();
    
    auto now = std::chrono::steady_clock::now();
    auto duration = std::chrono::duration_cast<std::chrono::seconds>(now - stats.start_time);
    
    std::cout << "\rRecording time: " << duration.count() << "s | ";
    
    if (stats.input_active) {
        auto input_duration = std::chrono::duration_cast<std::chrono::seconds>(now - stats.last_input_time);
        std::cout << "Input: " << stats.input_frames_captured << " frames (" 
                  << (input_duration.count() < 3 ? "ACTIVE" : "IDLE") << ") | ";
    } else {
        std::cout << "Input: DISABLED | ";
    }
    
    if (stats.output_active) {
        auto output_duration = std::chrono::duration_cast<std::chrono::seconds>(now - stats.last_output_time);
        std::cout << "Output: " << stats.output_frames_captured << " frames (" 
                  << (output_duration.count() < 3 ? "ACTIVE" : "IDLE") << ")";
    } else {
        std::cout << "Output: DISABLED";
    }
    
    if (verbose) {
        std::cout << std::endl;
        std::cout << "Current input device: " << capture.getCurrentSource() << std::endl;
        
        if (!capture.getLastErrorInput().empty()) {
            std::cout << "Input error: " << capture.getLastErrorInput() << std::endl;
        }
        if (!capture.getLastErrorOutput().empty()) {
            std::cout << "Output error: " << capture.getLastErrorOutput() << std::endl;
        }
    }
    
    std::cout << std::flush;
}

int main(int argc, char* argv[]) {
    // Установка обработчиков сигналов
    signal(SIGINT, signalHandler);
    signal(SIGTERM, signalHandler);
    
    // Параметры по умолчанию
    int input_device = -1;
    int output_device = -1;
    std::string input_file = "input_audio.wav";
    std::string output_file = "output_audio.wav";
    AudioFormat input_format = AudioFormat::MONO_16K;
    AudioFormat output_format = AudioFormat::MONO_16K;
    bool enable_input = true;
    bool enable_output = true;
    bool enable_mixer = false;
    int duration = 0; // 0 = ручная остановка
    bool list_devices = false;
    bool verbose = false;
    std::string mixed_file = "mixed_stereo.wav";
    
    // Парсинг аргументов
    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        
        if (arg == "-h" || arg == "--help") {
            printUsage(argv[0]);
            return 0;
        } else if (arg == "-l" || arg == "--list") {
            list_devices = true;
        } else if (arg == "-i" || arg == "--input-device") {
            if (i + 1 < argc) {
                input_device = std::atoi(argv[++i]);
            } else {
                std::cerr << "Error: --input-device requires a number" << std::endl;
                return 1;
            }
        } else if (arg == "-o" || arg == "--output-device") {
            if (i + 1 < argc) {
                output_device = std::atoi(argv[++i]);
            } else {
                std::cerr << "Error: --output-device requires a number" << std::endl;
                return 1;
            }
        } else if (arg == "--input-file") {
            if (i + 1 < argc) {
                input_file = argv[++i];
            } else {
                std::cerr << "Error: --input-file requires a filename" << std::endl;
                return 1;
            }
        } else if (arg == "--output-file") {
            if (i + 1 < argc) {
                output_file = argv[++i];
            } else {
                std::cerr << "Error: --output-file requires a filename" << std::endl;
                return 1;
            }
        } else if (arg == "--input-format") {
            if (i + 1 < argc) {
                try {
                    input_format = parseFormat(argv[++i]);
                } catch (const std::exception& e) {
                    std::cerr << "Error: " << e.what() << std::endl;
                    return 1;
                }
            } else {
                std::cerr << "Error: --input-format requires a format" << std::endl;
                return 1;
            }
        } else if (arg == "--output-format") {
            if (i + 1 < argc) {
                try {
                    output_format = parseFormat(argv[++i]);
                } catch (const std::exception& e) {
                    std::cerr << "Error: " << e.what() << std::endl;
                    return 1;
                }
            } else {
                std::cerr << "Error: --output-format requires a format" << std::endl;
                return 1;
            }
        } else if (arg == "--disable-input") {
            enable_input = false;
        } else if (arg == "--disable-output") {
            enable_output = false;
        } else if (arg == "--enable-mixer") {
            enable_mixer = true;
        } else if (arg == "--mixed-file") {
            if (i + 1 < argc) {
                mixed_file = argv[++i];
            } else {
                std::cerr << "Error: --mixed-file requires a filename" << std::endl;
                return 1;
            }
        } else if (arg == "-t" || arg == "--time") {
            if (i + 1 < argc) {
                duration = std::atoi(argv[++i]);
            } else {
                std::cerr << "Error: --time requires a number" << std::endl;
                return 1;
            }
        } else if (arg == "-v" || arg == "--verbose") {
            verbose = true;
        } else {
            std::cerr << "Error: Unknown argument: " << arg << std::endl;
            printUsage(argv[0]);
            return 1;
        }
    }
    
    // Создание DuplexAudioCapture
    g_capture = std::make_unique<DuplexAudioCapture>();
    
    // Показать список устройств если нужно
    if (list_devices) {
        printDevices(*g_capture);
        return 0;
    }
    
    // Проверка параметров
    if (!enable_input && !enable_output) {
        std::cerr << "Error: Cannot disable both input and output recording" << std::endl;
        return 1;
    }
    
    if (enable_input && input_device == -1) {
        std::cerr << "Error: Input device not specified. Use -i or --input-device" << std::endl;
        std::cerr << "Use --list to see available devices" << std::endl;
        return 1;
    }
    
    if (enable_output && output_device == -1) {
        std::cerr << "Error: Output device not specified. Use -o or --output-device" << std::endl;
        std::cerr << "Use --list to see available devices" << std::endl;
        return 1;
    }
    
    // Получение имен устройств
    std::string input_device_name;
    std::string output_device_name;
    
    if (enable_input) {
        auto input_devices = g_capture->getAvailableInputDevices();
        if (input_device < 1 || input_device > static_cast<int>(input_devices.size())) {
            std::cerr << "Error: Invalid input device number: " << input_device << std::endl;
            return 1;
        }
        // Получаем имя устройства через внутренний AudioCapture
        input_device_name = g_capture->getSourceNameByIndex(input_device - 1);
        if (input_device_name.empty()) {
            std::cerr << "Error: Could not get input device name for device " << input_device << std::endl;
            return 1;
        }
    }
    
    if (enable_output) {
        auto output_devices = g_capture->getAvailableOutputDevices();
        if (output_device < 1 || output_device > static_cast<int>(output_devices.size())) {
            std::cerr << "Error: Invalid output device number: " << output_device << std::endl;
            return 1;
        }
        // Для выходного устройства также используем getSourceNameByIndex
        // Он будет искать в выходных устройствах если не найдет в входных
        output_device_name = g_capture->getSourceNameByIndex(output_device - 1);
        if (output_device_name.empty()) {
            std::cerr << "Error: Could not get output device name for device " << output_device << std::endl;
            return 1;
        }
    }
    
    // Настройка конфигурации
    DuplexConfig config;
    config.input_format = input_format;
    config.output_format = output_format;
    config.input_device = input_device_name;
    config.output_device = output_device_name;
    config.input_output_file = enable_input ? input_file : "";
    config.output_output_file = enable_output ? output_file : "";
    config.enable_input = enable_input;
    config.enable_output = enable_output;
    config.enable_mixer = enable_mixer;
    config.mixed_output_file = enable_mixer ? mixed_file : "";
    
    // Инициализация
    if (!g_capture->initialize(config)) {
        std::cerr << "Error: Failed to initialize duplex audio capture" << std::endl;
        if (!g_capture->getLastErrorInput().empty()) {
            std::cerr << "Input error: " << g_capture->getLastErrorInput() << std::endl;
        }
        if (!g_capture->getLastErrorOutput().empty()) {
            std::cerr << "Output error: " << g_capture->getLastErrorOutput() << std::endl;
        }
        return 1;
    }
    
    // Вывод информации о записи
    std::cout << "=== Duplex Audio Recording ===" << std::endl;
    std::cout << std::endl;
    
    if (enable_input) {
        std::cout << "Input Device: " << input_device << " (" << input_device_name << ")" << std::endl;
        std::cout << "Input File: " << input_file << std::endl;
        std::cout << "Input Format: " << (input_format == AudioFormat::MONO_16K ? "mono16k" : "stereo44k") << std::endl;
    }
    
    if (enable_output) {
        std::cout << "Output Device: " << output_device << " (" << output_device_name << ")" << std::endl;
        std::cout << "Output File: " << output_file << std::endl;
        std::cout << "Output Format: " << (output_format == AudioFormat::STEREO_44K ? "stereo44k" : "mono16k") << std::endl;
    }
    
    if (enable_mixer) {
        std::cout << "Mixer: ENABLED" << std::endl;
        std::cout << "Mixed File: " << mixed_file << std::endl;
        std::cout << "Mixed Format: Stereo with identical L/R channels" << std::endl;
    }
    
    std::cout << "Duration: " << (duration == 0 ? "Manual stop (Ctrl+C)" : std::to_string(duration) + " seconds") << std::endl;
    std::cout << std::endl;
    
    // Начало записи
    if (!g_capture->startCapture()) {
        std::cerr << "Error: Failed to start recording" << std::endl;
        if (!g_capture->getLastErrorInput().empty()) {
            std::cerr << "Input error: " << g_capture->getLastErrorInput() << std::endl;
        }
        if (!g_capture->getLastErrorOutput().empty()) {
            std::cerr << "Output error: " << g_capture->getLastErrorOutput() << std::endl;
        }
        return 1;
    }
    
    std::cout << "Recording started... Press Ctrl+C to stop" << std::endl;
    std::cout << std::endl;
    
    // Основной цикл записи
    auto start_time = std::chrono::steady_clock::now();
    
    while (g_running && g_capture->isRunning()) {
        // Проверяем флаг остановки от сигнала
        if (g_should_stop) {
            std::cout << std::endl;
            std::cout << "Signal received, stopping..." << std::endl;
            break;
        }
        
        if (duration > 0) {
            auto elapsed = std::chrono::duration_cast<std::chrono::seconds>(
                std::chrono::steady_clock::now() - start_time);
            if (elapsed.count() >= duration) {
                std::cout << std::endl;
                std::cout << "Recording duration reached. Stopping..." << std::endl;
                break;
            }
        }
        
        // Вывод статистики
        printStats(*g_capture, verbose);
        
        // Проверка ошибок
        if (!g_capture->getLastErrorInput().empty() || !g_capture->getLastErrorOutput().empty()) {
            if (verbose) {
                std::cout << std::endl;
            }
        }
        
        // Небольшая задержка
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }
    
    // Остановка записи
    g_capture->stopCapture();
    
    std::cout << std::endl;
    std::cout << "Recording stopped." << std::endl;
    
    // Финальная статистика
    auto final_stats = g_capture->getStats();
    auto total_duration = std::chrono::duration_cast<std::chrono::seconds>(
        std::chrono::steady_clock::now() - final_stats.start_time);
    
    std::cout << "Total recording time: " << total_duration.count() << " seconds" << std::endl;
    
    if (enable_input) {
        std::cout << "Input frames captured: " << final_stats.input_frames_captured << std::endl;
        std::cout << "Input file: " << input_file << std::endl;
    }
    
    if (enable_output) {
        std::cout << "Output frames captured: " << final_stats.output_frames_captured << std::endl;
        std::cout << "Output file: " << output_file << std::endl;
    }
    
    if (enable_mixer) {
        auto mixer_stats = g_capture->getMixerStats();
        std::cout << "Mixer frames processed: " << mixer_stats.frames_processed << std::endl;
        std::cout << "Mixer clipping events: " << mixer_stats.clipping_events << std::endl;
        std::cout << "Mixed file: " << mixed_file << std::endl;
    }
    
    std::cout << std::endl;
    std::cout << "Done!" << std::endl;
    
    return 0;
}
