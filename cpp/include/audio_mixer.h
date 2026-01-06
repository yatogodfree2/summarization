#ifndef AUDIO_MIXER_H
#define AUDIO_MIXER_H

#include "audio_capture.h"
#include <vector>
#include <memory>
#include <mutex>
#include <atomic>
#include <fstream>

struct MixerConfig {
    size_t sample_rate = 16000;
    size_t channels = 2; // stereo output
    size_t chunk_duration_ms = 20;
    float max_gain = 0.8f; // максимальная громкость для предотвращения клиппинга
    bool enable_limiter = true; // ограничитель для предотвращения клиппинга
};

class AudioMixer {
public:
    AudioMixer();
    ~AudioMixer();
    
    bool initialize(const MixerConfig& config);
    void addAudioSource(const float* audio_data, size_t frames, const AudioConfig& source_config);
    void processMixedAudio();
    void setOutputFile(const std::string& filename);
    void startMixing();
    void stopMixing();
    bool isRunning() const;
    
    // Получение смешанного аудио для внешнего использования
    std::vector<float> getMixedAudioChunk() const;
    
    // Статистика
    struct MixerStats {
        size_t frames_processed = 0;
        size_t clipping_events = 0;
        float current_peak_level = 0.0f;
        float average_level = 0.0f;
    };
    
    MixerStats getStats() const;
    void resetStats();

private:
    // Конфигурация
    MixerConfig config_;
    
    // Буферы для смешивания
    std::vector<float> mix_buffer_;
    std::vector<float> output_buffer_;
    std::vector<float> limiter_buffer_;
    
    // WAV заголовок для выходного файла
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
    
    // Состояние
    std::atomic<bool> is_running_;
    std::atomic<bool> should_stop_;
    
    // Файл для записи
    std::ofstream output_file_;
    std::string output_filename_;
    uint32_t data_size_written_;
    
    // Синхронизация
    mutable std::mutex buffer_mutex_;
    mutable std::mutex stats_mutex_;
    
    // Статистика
    MixerStats stats_;
    
    // Приватные методы
    void mixAudioSources();
    void applyLimiter(std::vector<float>& buffer);
    void createStereoOutput(const std::vector<float>& mono_input);
    bool initializeWavFile();
    void writeWavData(const std::vector<float>& audio_data);
    void finalizeWavFile();
    WavHeader createWavHeader(uint32_t data_size);
    void writeWavHeader(const WavHeader& header);
    void updateWavHeader(const WavHeader& header);
    void updateStats(const std::vector<float>& buffer);
    float calculatePeakLevel(const std::vector<float>& buffer) const;
    float calculateAverageLevel(const std::vector<float>& buffer) const;
    
    // Конвертация аудио форматов
    std::vector<float> convertToMixerFormat(const float* audio_data, size_t frames, const AudioConfig& source_config);
    void resampleAudio(const std::vector<float>& input, size_t input_sample_rate, std::vector<float>& output);
};

#endif // AUDIO_MIXER_H
