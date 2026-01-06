#include "audio_mixer.h"
#include <iostream>
#include <cstring>
#include <algorithm>
#include <cmath>
#include <chrono>

AudioMixer::AudioMixer() 
    : is_running_(false)
    , should_stop_(false)
    , data_size_written_(0) {
    
    // Инициализация статистики
    resetStats();
}

AudioMixer::~AudioMixer() {
    stopMixing();
}

bool AudioMixer::initialize(const MixerConfig& config) {
    std::lock_guard<std::mutex> lock(buffer_mutex_);
    
    config_ = config;
    
    // Расчет размера буфера
    size_t frames_per_chunk = (config_.sample_rate * config_.chunk_duration_ms) / 1000;
    size_t buffer_size = frames_per_chunk * config_.channels;
    
    // Инициализация буферов
    mix_buffer_.resize(frames_per_chunk, 0.0f);
    output_buffer_.resize(buffer_size, 0.0f);
    limiter_buffer_.resize(frames_per_chunk, 0.0f);
    
    return true;
}

void AudioMixer::addAudioSource(const float* audio_data, size_t frames, const AudioConfig& source_config) {
    if (!is_running_ || should_stop_) {
        return;
    }
    
    std::lock_guard<std::mutex> lock(buffer_mutex_);
    
    // Конвертация аудио в формат микшера
    std::vector<float> converted_audio = convertToMixerFormat(audio_data, frames, source_config);
    
    // Добавление к миксу
    mixAudioSources();
    
    // Накопление нового аудио в mix_buffer_
    size_t min_frames = std::min(converted_audio.size(), mix_buffer_.size());
    for (size_t i = 0; i < min_frames; ++i) {
        mix_buffer_[i] += converted_audio[i];
    }
}

void AudioMixer::processMixedAudio() {
    if (!is_running_ || should_stop_) {
        return;
    }
    
    std::lock_guard<std::mutex> lock(buffer_mutex_);
    
    // Применение лимитера для предотвращения клиппинга
    if (config_.enable_limiter) {
        applyLimiter(mix_buffer_);
    }
    
    // Создание стерео выхода с идентичными каналами
    createStereoOutput(mix_buffer_);
    
    // Запись в файл
    if (output_file_.is_open()) {
        writeWavData(output_buffer_);
    }
    
    // Обновление статистики
    updateStats(mix_buffer_);
    
    // Очистка буфера микса для следующего чанка
    std::fill(mix_buffer_.begin(), mix_buffer_.end(), 0.0f);
}

void AudioMixer::setOutputFile(const std::string& filename) {
    std::lock_guard<std::mutex> lock(buffer_mutex_);
    
    // Закрытие предыдущего файла
    if (output_file_.is_open()) {
        finalizeWavFile();
        output_file_.close();
    }
    
    output_filename_ = filename;
    data_size_written_ = 0;
    
    // Открытие нового файла
    output_file_.open(filename, std::ios::binary);
    if (output_file_.is_open()) {
        initializeWavFile();
    }
}

void AudioMixer::startMixing() {
    should_stop_ = false;
    is_running_ = true;
    
    std::cout << "Audio mixer started" << std::endl;
}

void AudioMixer::stopMixing() {
    should_stop_ = true;
    is_running_ = false;
    
    // Финализация WAV файла
    if (output_file_.is_open()) {
        finalizeWavFile();
        output_file_.close();
    }
    
    std::cout << "Audio mixer stopped" << std::endl;
}

bool AudioMixer::isRunning() const {
    return is_running_;
}

std::vector<float> AudioMixer::getMixedAudioChunk() const {
    std::lock_guard<std::mutex> lock(buffer_mutex_);
    return output_buffer_;
}

AudioMixer::MixerStats AudioMixer::getStats() const {
    std::lock_guard<std::mutex> lock(stats_mutex_);
    return stats_;
}

void AudioMixer::resetStats() {
    std::lock_guard<std::mutex> lock(stats_mutex_);
    stats_ = MixerStats{};
}

void AudioMixer::mixAudioSources() {
    // В этой простой реализации мы просто накапливаем аудио в mix_buffer_
    // В более сложной версии можно было бы управлять несколькими источниками отдельно
}

void AudioMixer::applyLimiter(std::vector<float>& buffer) {
    if (buffer.empty()) return;
    
    // Вычисление пикового уровня
    float peak_level = calculatePeakLevel(buffer);
    
    // Если уровень превышает порог, применяем компрессию
    if (peak_level > config_.max_gain) {
        float compression_ratio = config_.max_gain / peak_level;
        
        // Применение мягкой компрессии для предотвращения клиппинга
        for (auto& sample : buffer) {
            float abs_sample = std::abs(sample);
            if (abs_sample > config_.max_gain) {
                // Мягкое ограничение (soft clipping)
                float sign = (sample > 0) ? 1.0f : -1.0f;
                sample = sign * config_.max_gain * std::tanh(abs_sample / config_.max_gain);
            } else {
                sample *= compression_ratio;
            }
        }
        
        // Обновление статистики клиппинга
        std::lock_guard<std::mutex> lock(stats_mutex_);
        stats_.clipping_events++;
    }
}

void AudioMixer::createStereoOutput(const std::vector<float>& mono_input) {
    if (mono_input.empty()) return;
    
    // Создание стерео сигнала с идентичными каналами
    output_buffer_.resize(mono_input.size() * 2);
    
    for (size_t i = 0; i < mono_input.size(); ++i) {
        // Left channel
        output_buffer_[i * 2] = mono_input[i];
        // Right channel (идентичен левому)
        output_buffer_[i * 2 + 1] = mono_input[i];
    }
}

bool AudioMixer::initializeWavFile() {
    if (!output_file_.is_open()) {
        return false;
    }
    
    // Создание заголовка с нулевым размером данных
    WavHeader header = createWavHeader(0);
    writeWavHeader(header);
    
    return true;
}

void AudioMixer::writeWavData(const std::vector<float>& audio_data) {
    if (!output_file_.is_open() || audio_data.empty()) {
        return;
    }
    
    // Конвертация float в 16-bit PCM
    std::vector<int16_t> pcm_data(audio_data.size());
    for (size_t i = 0; i < audio_data.size(); ++i) {
        // Ограничение диапазона [-1.0, 1.0]
        float sample = std::max(-1.0f, std::min(1.0f, audio_data[i]));
        // Конвертация в 16-bit
        pcm_data[i] = static_cast<int16_t>(sample * 32767.0f);
    }
    
    // Запись данных
    output_file_.write(reinterpret_cast<const char*>(pcm_data.data()), 
                      pcm_data.size() * sizeof(int16_t));
    
    data_size_written_ += pcm_data.size() * sizeof(int16_t);
}

void AudioMixer::finalizeWavFile() {
    if (!output_file_.is_open()) {
        return;
    }
    
    // Обновление заголовка с реальным размером данных
    WavHeader header = createWavHeader(data_size_written_);
    updateWavHeader(header);
}

AudioMixer::WavHeader AudioMixer::createWavHeader(uint32_t data_size) {
    WavHeader header{};
    
    // RIFF header
    memcpy(header.riff, "RIFF", 4);
    header.chunk_size = 36 + data_size;
    memcpy(header.wave, "WAVE", 4);
    
    // fmt chunk
    memcpy(header.fmt, "fmt ", 4);
    header.fmt_chunk_size = 16;
    header.audio_format = 1; // PCM
    header.channels = config_.channels;
    header.sample_rate = config_.sample_rate;
    header.bits_per_sample = 16;
    header.byte_rate = config_.sample_rate * config_.channels * (header.bits_per_sample / 8);
    header.block_align = config_.channels * (header.bits_per_sample / 8);
    
    // data chunk
    memcpy(header.data, "data", 4);
    header.data_size = data_size;
    
    return header;
}

void AudioMixer::writeWavHeader(const WavHeader& header) {
    output_file_.write(reinterpret_cast<const char*>(&header), sizeof(WavHeader));
}

void AudioMixer::updateWavHeader(const WavHeader& header) {
    auto current_pos = output_file_.tellp();
    output_file_.seekp(0);
    writeWavHeader(header);
    output_file_.seekp(current_pos);
}

void AudioMixer::updateStats(const std::vector<float>& buffer) {
    if (buffer.empty()) return;
    
    std::lock_guard<std::mutex> lock(stats_mutex_);
    
    stats_.frames_processed += buffer.size();
    stats_.current_peak_level = calculatePeakLevel(buffer);
    stats_.average_level = calculateAverageLevel(buffer);
}

float AudioMixer::calculatePeakLevel(const std::vector<float>& buffer) const {
    if (buffer.empty()) return 0.0f;
    
    auto max_it = std::max_element(buffer.begin(), buffer.end(), 
                                  [](float a, float b) { return std::abs(a) < std::abs(b); });
    return std::abs(*max_it);
}

float AudioMixer::calculateAverageLevel(const std::vector<float>& buffer) const {
    if (buffer.empty()) return 0.0f;
    
    float sum = 0.0f;
    for (float sample : buffer) {
        sum += std::abs(sample);
    }
    return sum / buffer.size();
}

std::vector<float> AudioMixer::convertToMixerFormat(const float* audio_data, size_t frames, const AudioConfig& source_config) {
    std::vector<float> converted;
    
    // Если исходный формат уже совпадает с форматом микшера
    if (source_config.sample_rate == config_.sample_rate) {
        // Если моно - просто копируем
        if (source_config.channels == 1) {
            converted.assign(audio_data, audio_data + frames);
        } 
        // Если стерео - суммируем каналы в моно
        else if (source_config.channels == 2) {
            converted.resize(frames);
            for (size_t i = 0; i < frames; ++i) {
                converted[i] = (audio_data[i * 2] + audio_data[i * 2 + 1]) * 0.5f;
            }
        }
    } else {
        // Если нужна ресемпляция
        std::vector<float> temp_audio;
        
        // Сначала конвертируем в моно если нужно
        if (source_config.channels == 2) {
            temp_audio.resize(frames);
            for (size_t i = 0; i < frames; ++i) {
                temp_audio[i] = (audio_data[i * 2] + audio_data[i * 2 + 1]) * 0.5f;
            }
        } else {
            temp_audio.assign(audio_data, audio_data + frames);
        }
        
        // Затем ресемплируем
        resampleAudio(temp_audio, source_config.sample_rate, converted);
    }
    
    return converted;
}

void AudioMixer::resampleAudio(const std::vector<float>& input, size_t input_sample_rate, std::vector<float>& output) {
    if (input.empty()) return;
    
    // Простейшая линейная интерполяция
    double ratio = static_cast<double>(config_.sample_rate) / input_sample_rate;
    size_t output_size = static_cast<size_t>(input.size() * ratio);
    
    output.resize(output_size);
    
    for (size_t i = 0; i < output_size; ++i) {
        double source_index = i / ratio;
        size_t index1 = static_cast<size_t>(source_index);
        size_t index2 = std::min(index1 + 1, input.size() - 1);
        double fraction = source_index - index1;
        
        output[i] = input[index1] * (1.0 - fraction) + input[index2] * fraction;
    }
}
