#include "duplex_audio_capture.h"
#include <iostream>
#include <chrono>
#include <thread>

int main() {
    // Создание конфигурации
    DuplexConfig config;
    config.input_format = AudioFormat::MONO_16K;
    config.output_format = AudioFormat::MONO_16K;
    config.enable_input = true;
    config.enable_output = true;
    config.enable_mixer = true; // Включаем микшер
    
    // Установка файлов для записи
    config.input_output_file = "input_audio.wav";
    config.output_output_file = "output_audio.wav";
    config.mixed_output_file = "mixed_stereo_audio.wav"; // Стерео выход микшера
    
    // Создание и инициализация DuplexAudioCapture
    DuplexAudioCapture capture;
    
    if (!capture.initialize(config)) {
        std::cerr << "Failed to initialize audio capture: " << capture.getLastError() << std::endl;
        return 1;
    }
    
    // Получение доступных устройств
    auto input_devices = capture.getAvailableInputDevices();
    auto output_devices = capture.getAvailableOutputDevices();
    
    std::cout << "Available input devices:" << std::endl;
    for (size_t i = 0; i < input_devices.size(); ++i) {
        std::cout << i << ": " << input_devices[i] << std::endl;
    }
    
    std::cout << "\nAvailable output devices:" << std::endl;
    for (size_t i = 0; i < output_devices.size(); ++i) {
        std::cout << i << ": " << output_devices[i] << std::endl;
    }
    
    // Запуск захвата
    if (!capture.startCapture()) {
        std::cerr << "Failed to start capture: " << capture.getLastError() << std::endl;
        return 1;
    }
    
    std::cout << "Audio capture started with mixer..." << std::endl;
    std::cout << "Recording for 30 seconds..." << std::endl;
    
    // Запись в течение 30 секунд
    auto start_time = std::chrono::steady_clock::now();
    while (std::chrono::steady_clock::now() - start_time < std::chrono::seconds(30)) {
        // Вывод статистики каждые 5 секунд
        static auto last_stats_time = start_time;
        auto current_time = std::chrono::steady_clock::now();
        
        if (current_time - last_stats_time >= std::chrono::seconds(5)) {
            auto stats = capture.getStats();
            auto mixer_stats = capture.getMixerStats();
            
            std::cout << "\n--- Statistics ---" << std::endl;
            std::cout << "Input frames: " << stats.input_frames_captured << std::endl;
            std::cout << "Output frames: " << stats.output_frames_captured << std::endl;
            std::cout << "Input active: " << (stats.input_active ? "Yes" : "No") << std::endl;
            std::cout << "Output active: " << (stats.output_active ? "Yes" : "No") << std::endl;
            
            std::cout << "\n--- Mixer Statistics ---" << std::endl;
            std::cout << "Frames processed: " << mixer_stats.frames_processed << std::endl;
            std::cout << "Clipping events: " << mixer_stats.clipping_events << std::endl;
            std::cout << "Current peak level: " << mixer_stats.current_peak_level << std::endl;
            std::cout << "Average level: " << mixer_stats.average_level << std::endl;
            
            last_stats_time = current_time;
        }
        
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }
    
    // Остановка захвата
    capture.stopCapture();
    
    std::cout << "\nAudio capture stopped." << std::endl;
    std::cout << "Files created:" << std::endl;
    std::cout << "- input_audio.wav (mono input)" << std::endl;
    std::cout << "- output_audio.wav (mono output)" << std::endl;
    std::cout << "- mixed_stereo_audio.wav (stereo mixed output)" << std::endl;
    
    return 0;
}
