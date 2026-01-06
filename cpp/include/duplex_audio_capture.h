#ifndef DUPLEX_AUDIO_CAPTURE_H
#define DUPLEX_AUDIO_CAPTURE_H

#include "audio_capture.h"
#include "audio_mixer.h"
#include <string>
#include <memory>
#include <functional>
#include <mutex>
#include <atomic>
#include <thread>
#include <chrono>
#include <fstream>
#include <vector>
#include <queue>
#include <condition_variable>

enum class DuplexState {
    STOPPED = 0,
    STARTING = 1,
    RUNNING = 2,
    STOPPING = 3
};

struct DuplexConfig {
    AudioFormat input_format = AudioFormat::MONO_16K;
    AudioFormat output_format = AudioFormat::MONO_16K;
    std::string input_device = "";
    std::string output_device = "";
    std::string input_output_file = "";
    std::string output_output_file = "";
    std::string mixed_output_file = ""; // Выходной файл микшера
    bool enable_input = true;
    bool enable_output = true;
    bool enable_mixer = true; // Включение микшера
};

class DuplexAudioCapture {
public:
    DuplexAudioCapture();
    ~DuplexAudioCapture();
    
    // Инициализация и конфигурация
    bool initialize(const DuplexConfig& config);
    void setInputDevice(const std::string& device_name);
    void setOutputDevice(const std::string& device_name);
    void setInputFormat(AudioFormat format);
    void setOutputFormat(AudioFormat format);
    
    // Управление записью
    bool startCapture();
    void stopCapture();
    bool isRunning() const;
    DuplexState getState() const;
    
    // Устройства
    std::vector<std::string> getAvailableInputDevices();
    std::vector<std::string> getAvailableOutputDevices();
    std::string getSourceNameByIndex(int index);
    std::string getCurrentSource() const;
    
    // Ошибки и статус
    std::string getLastError() const;
    std::string getLastErrorInput() const;
    std::string getLastErrorOutput() const;
    
    // Статистика
    struct CaptureStats {
        size_t input_frames_captured = 0;
        size_t output_frames_captured = 0;
        std::chrono::steady_clock::time_point start_time;
        std::chrono::steady_clock::time_point last_input_time;
        std::chrono::steady_clock::time_point last_output_time;
        bool input_active = false;
        bool output_active = false;
    };
    
    CaptureStats getStats() const;
    void resetStats();
    
    // Микшер
    AudioMixer::MixerStats getMixerStats() const;
    void resetMixerStats();
    std::vector<float> getMixedAudioChunk() const;
    
private:
    // Аудиозахват для каждого потока
    std::unique_ptr<AudioCapture> input_capture_;
    std::unique_ptr<AudioCapture> output_capture_;
    
    // Микшер для объединения аудио источников
    std::unique_ptr<AudioMixer> audio_mixer_;
    
    // Конфигурация
    DuplexConfig config_;
    
    // Состояние
    std::atomic<DuplexState> state_;
    std::atomic<bool> should_stop_;
    
    // Файлы для записи
    std::ofstream input_file_;
    std::ofstream output_file_;
    
    // WAV заголовки
    struct WavHeader {
        char riff[4];
        uint32_t chunk_size;
        char wave[4];
        char fmt[4];
        uint32_t fmt_chunk_size;
        uint16_t audio_format;
        uint16_t channels;
        uint32_t sample_rate;
        uint32_t byte_rate;
        uint16_t block_align;
        uint16_t bits_per_sample;
        char data[4];
        uint32_t data_size;
    };
    
    // WAV данные
    uint32_t input_data_size_written_ = 0;
    uint32_t output_data_size_written_ = 0;
    
    // Синхронизация
    mutable std::mutex stats_mutex_;
    CaptureStats stats_;
    
    // Ошибки
    mutable std::mutex error_mutex_;
    std::string last_error_;
    std::string last_error_input_;
    std::string last_error_output_;
    
    // Приватные методы
    bool initializeWavFile(std::ofstream& file, const AudioConfig& config);
    bool writeWavData(std::ofstream& file, const float* audio_data, size_t frames, 
                      const AudioConfig& config, uint32_t& data_size_written);
    void finalizeWavFile(std::ofstream& file, uint32_t data_size_written);
    void updateStats(bool is_input, size_t frames);
    void setError(const std::string& error);
    void setErrorInput(const std::string& error);
    void setErrorOutput(const std::string& error);
    
    // Постобработка микширования после записи
    bool postProcessMixing();
    bool mixAudioFilesParallel(const std::string& input_file, const std::string& output_file,
                              const AudioConfig& input_config, const AudioConfig& output_config,
                              bool input_exists, bool output_exists);
    bool mixAudioFile(const std::string& filename, const AudioConfig& config, bool /*is_input*/);
    
    // Анализ и нормализация громкости
    float calculateFileRMS(const std::string& filename, const AudioConfig& config);
    void applyGainNormalization(std::vector<float>& audio_data, float target_rms, float current_rms);
    
    // Callback функции
    void onInputAudio(const float* audio_data, size_t frames, const AudioConfig& config);
    void onOutputAudio(const float* audio_data, size_t frames, const AudioConfig& config);
    
    // WAV функции
    WavHeader createWavHeader(const AudioConfig& config, uint32_t data_size);
    void writeWavHeader(std::ofstream& file, const WavHeader& header);
    void updateWavHeader(std::ofstream& file, const WavHeader& header);
};

#endif // DUPLEX_AUDIO_CAPTURE_H
