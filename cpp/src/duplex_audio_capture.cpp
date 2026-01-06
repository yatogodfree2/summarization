#include "duplex_audio_capture.h"
#include <iostream>
#include <cstring>
#include <chrono>
#include <iomanip>
#include <cmath>

DuplexAudioCapture::DuplexAudioCapture() 
    : state_(DuplexState::STOPPED)
    , should_stop_(false) {
    
    input_capture_ = std::make_unique<AudioCapture>();
    output_capture_ = std::make_unique<AudioCapture>();
    audio_mixer_ = std::make_unique<AudioMixer>();
    
    // Инициализация статистики
    stats_.start_time = std::chrono::steady_clock::now();
    stats_.last_input_time = stats_.start_time;
    stats_.last_output_time = stats_.start_time;
}

DuplexAudioCapture::~DuplexAudioCapture() {
    try {
        if (state_ != DuplexState::STOPPED) {
            should_stop_ = true;
            // Даем время на завершение, но не ждем долго
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
        }
    } catch (...) {
        // Игнорируем исключения в деструкторе
    }
}

bool DuplexAudioCapture::initialize(const DuplexConfig& config) {
    std::lock_guard<std::mutex> lock(error_mutex_);
    
    config_ = config;
    
    // Инициализация входного захвата
    if (config_.enable_input) {
        if (!input_capture_->initialize(config_.input_format)) {
            setErrorInput("Failed to initialize input audio capture");
            return false;
        }
        
        if (!config_.input_device.empty()) {
            if (!input_capture_->selectSource(config_.input_device)) {
                setErrorInput("Failed to select input device: " + config_.input_device);
                return false;
            }
        }
        
        // Установка callback для входного аудио
        input_capture_->setAudioCallback([this](const float* audio_data, size_t frames, const AudioConfig& config) {
            this->onInputAudio(audio_data, frames, config);
        });
    }
    
    // Инициализация выходного захвата
    if (config_.enable_output) {
        if (!output_capture_->initialize(config_.output_format)) {
            setErrorOutput("Failed to initialize output audio capture");
            return false;
        }
        
        if (!config_.output_device.empty()) {
            if (!output_capture_->selectSource(config_.output_device)) {
                setErrorOutput("Failed to select output device: " + config_.output_device);
                return false;
            }
        }
        
        // Установка callback для выходного аудио
        output_capture_->setAudioCallback([this](const float* audio_data, size_t frames, const AudioConfig& config) {
            this->onOutputAudio(audio_data, frames, config);
        });
    }
    
    // Инициализация микшера
    if (config_.enable_mixer) {
        MixerConfig mixer_config;
        AudioConfig input_audio_config = AudioConfig::fromFormat(config_.input_format);
        
        // Используем общую частоту дискретизации
        mixer_config.sample_rate = input_audio_config.sample_rate;
        mixer_config.channels = 2; // стерео выход
        mixer_config.chunk_duration_ms = input_audio_config.chunk_duration_ms;
        mixer_config.max_gain = 0.8f;
        mixer_config.enable_limiter = true;
        
        if (!audio_mixer_->initialize(mixer_config)) {
            setError("Failed to initialize audio mixer");
            return false;
        }
        
        // Установка выходного файла для микшера
        if (!config_.mixed_output_file.empty()) {
            audio_mixer_->setOutputFile(config_.mixed_output_file);
        }
    }
    
    return true;
}

void DuplexAudioCapture::setInputDevice(const std::string& device_name) {
    config_.input_device = device_name;
    if (input_capture_) {
        input_capture_->selectSource(device_name);
    }
}

void DuplexAudioCapture::setOutputDevice(const std::string& device_name) {
    config_.output_device = device_name;
    if (output_capture_) {
        output_capture_->selectSource(device_name);
    }
}

void DuplexAudioCapture::setInputFormat(AudioFormat format) {
    config_.input_format = format;
    if (input_capture_) {
        input_capture_->initialize(format);
    }
}

void DuplexAudioCapture::setOutputFormat(AudioFormat format) {
    config_.output_format = format;
    if (output_capture_) {
        output_capture_->initialize(format);
    }
}

bool DuplexAudioCapture::startCapture() {
    if (state_ != DuplexState::STOPPED) {
        setError("Capture is already running or stopping");
        return false;
    }
    
    state_ = DuplexState::STARTING;
    should_stop_ = false;
    
    // Сброс статистики
    resetStats();
    input_data_size_written_ = 0;
    output_data_size_written_ = 0;
    
    // Открытие файлов для записи
    bool input_file_ok = true;
    bool output_file_ok = true;
    
    if (config_.enable_input && !config_.input_output_file.empty()) {
        input_file_.open(config_.input_output_file, std::ios::binary);
        if (!input_file_.is_open()) {
            setErrorInput("Failed to open input file: " + config_.input_output_file);
            input_file_ok = false;
        } else {
            AudioConfig input_config = AudioConfig::fromFormat(config_.input_format);
            if (!initializeWavFile(input_file_, input_config)) {
                setErrorInput("Failed to initialize WAV file for input");
                input_file_ok = false;
                input_file_.close();
            }
        }
    }
    
    if (config_.enable_output && !config_.output_output_file.empty()) {
        output_file_.open(config_.output_output_file, std::ios::binary);
        if (!output_file_.is_open()) {
            setErrorOutput("Failed to open output file: " + config_.output_output_file);
            output_file_ok = false;
        } else {
            AudioConfig output_config = AudioConfig::fromFormat(config_.output_format);
            if (!initializeWavFile(output_file_, output_config)) {
                setErrorOutput("Failed to initialize WAV file for output");
                output_file_ok = false;
                output_file_.close();
            }
        }
    }
    
    if (!input_file_ok || !output_file_ok) {
        state_ = DuplexState::STOPPED;
        return false;
    }
    
    // Запуск захвата
    if (config_.enable_input && input_capture_) {
        input_capture_->startCapture();
        if (!input_capture_->isRunning()) {
            setErrorInput("Failed to start input capture");
            state_ = DuplexState::STOPPED;
            return false;
        }
    }
    
    if (config_.enable_output && output_capture_) {
        output_capture_->startCapture();
        if (!output_capture_->isRunning()) {
            setErrorOutput("Failed to start output capture");
            state_ = DuplexState::STOPPED;
            return false;
        }
    }
    
    // Запуск микшера
    if (config_.enable_mixer && audio_mixer_) {
        audio_mixer_->startMixing();
        if (!audio_mixer_->isRunning()) {
            setError("Failed to start audio mixer");
            state_ = DuplexState::STOPPED;
            return false;
        }
    }
    
    state_ = DuplexState::RUNNING;
    return true;
}

void DuplexAudioCapture::stopCapture() {
    if (state_ == DuplexState::STOPPED) {
        return;
    }
    
    state_ = DuplexState::STOPPING;
    should_stop_ = true;
    
    // Даем потокам время на завершение
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
    
    // Остановка захвата с таймаутом
    if (input_capture_ && input_capture_->isRunning()) {
        input_capture_->stopCapture();
    }
    
    if (output_capture_ && output_capture_->isRunning()) {
        output_capture_->stopCapture();
    }
    
    // Остановка микшера
    if (audio_mixer_ && audio_mixer_->isRunning()) {
        audio_mixer_->stopMixing();
    }
    
    // Закрытие файлов и обновление WAV заголовков
    try {
        if (input_file_.is_open()) {
            finalizeWavFile(input_file_, input_data_size_written_);
            input_file_.close();
        }
        
        if (output_file_.is_open()) {
            finalizeWavFile(output_file_, output_data_size_written_);
            output_file_.close();
        }
    } catch (const std::exception& e) {
        std::cerr << "Error closing files: " << e.what() << std::endl;
    }
    
    // Постобработка микширования после записи
    if (config_.enable_mixer) {
        postProcessMixing();
    }
    
    state_ = DuplexState::STOPPED;
}

bool DuplexAudioCapture::isRunning() const {
    return state_ == DuplexState::RUNNING;
}

DuplexState DuplexAudioCapture::getState() const {
    return state_;
}

std::vector<std::string> DuplexAudioCapture::getAvailableInputDevices() {
    if (input_capture_) {
        return input_capture_->getAvailableSources();
    }
    return {};
}

std::vector<std::string> DuplexAudioCapture::getAvailableOutputDevices() {
    if (output_capture_) {
        return output_capture_->getAvailableSources();
    }
    return {};
}

std::string DuplexAudioCapture::getSourceNameByIndex(int index) {
    // Сначала проверяем входные устройства
    auto input_devices = getAvailableInputDevices();
    if (index >= 0 && index < static_cast<int>(input_devices.size())) {
        if (input_capture_) {
            return input_capture_->getSourceNameByIndex(index);
        }
    }
    
    // Если не найдено в входных, проверяем выходные
    auto output_devices = getAvailableOutputDevices();
    if (index >= 0 && index < static_cast<int>(output_devices.size())) {
        if (output_capture_) {
            return output_capture_->getSourceNameByIndex(index);
        }
    }
    
    return "";
}

std::string DuplexAudioCapture::getCurrentSource() const {
    // Возвращаем текущее входное устройство как основное
    if (input_capture_) {
        return input_capture_->getCurrentSource();
    }
    return "";
}

std::string DuplexAudioCapture::getLastError() const {
    std::lock_guard<std::mutex> lock(error_mutex_);
    return last_error_;
}

std::string DuplexAudioCapture::getLastErrorInput() const {
    std::lock_guard<std::mutex> lock(error_mutex_);
    return last_error_input_;
}

std::string DuplexAudioCapture::getLastErrorOutput() const {
    std::lock_guard<std::mutex> lock(error_mutex_);
    return last_error_output_;
}

DuplexAudioCapture::CaptureStats DuplexAudioCapture::getStats() const {
    std::lock_guard<std::mutex> lock(stats_mutex_);
    return stats_;
}

void DuplexAudioCapture::resetStats() {
    std::lock_guard<std::mutex> lock(stats_mutex_);
    stats_ = CaptureStats();
    stats_.start_time = std::chrono::steady_clock::now();
    stats_.last_input_time = stats_.start_time;
    stats_.last_output_time = stats_.start_time;
}

bool DuplexAudioCapture::initializeWavFile(std::ofstream& file, const AudioConfig& config) {
    WavHeader header = createWavHeader(config, 0);
    writeWavHeader(file, header);
    return file.good();
}

bool DuplexAudioCapture::writeWavData(std::ofstream& file, const float* audio_data, size_t frames, 
                                     const AudioConfig& config, uint32_t& data_size_written) {
    // Конвертация float в 16-bit PCM
    std::vector<int16_t> pcm_data(frames * config.channels);
    for (size_t i = 0; i < frames * config.channels; ++i) {
        float sample = audio_data[i];
        // Ограничение диапазона
        if (sample > 1.0f) sample = 1.0f;
        if (sample < -1.0f) sample = -1.0f;
        pcm_data[i] = static_cast<int16_t>(sample * 32767.0f);
    }
    
    file.write(reinterpret_cast<const char*>(pcm_data.data()), pcm_data.size() * sizeof(int16_t));
    data_size_written += pcm_data.size() * sizeof(int16_t);
    
    return file.good();
}

void DuplexAudioCapture::finalizeWavFile(std::ofstream& file, uint32_t data_size_written) {
    // Обновление WAV заголовка с реальным размером данных
    file.seekp(0);
    AudioConfig config = AudioConfig::fromFormat(config_.input_format); // Используем входной формат как базовый
    WavHeader header = createWavHeader(config, data_size_written);
    writeWavHeader(file, header);
}

void DuplexAudioCapture::updateStats(bool is_input, size_t frames) {
    std::lock_guard<std::mutex> lock(stats_mutex_);
    
    if (is_input) {
        stats_.input_frames_captured += frames;
        stats_.last_input_time = std::chrono::steady_clock::now();
        stats_.input_active = true;
    } else {
        stats_.output_frames_captured += frames;
        stats_.last_output_time = std::chrono::steady_clock::now();
        stats_.output_active = true;
    }
}

void DuplexAudioCapture::setError(const std::string& error) {
    std::lock_guard<std::mutex> lock(error_mutex_);
    last_error_ = error;
    std::cerr << "DuplexAudioCapture Error: " << error << std::endl;
}

void DuplexAudioCapture::setErrorInput(const std::string& error) {
    std::lock_guard<std::mutex> lock(error_mutex_);
    last_error_input_ = error;
    std::cerr << "DuplexAudioCapture Input Error: " << error << std::endl;
}

void DuplexAudioCapture::setErrorOutput(const std::string& error) {
    std::lock_guard<std::mutex> lock(error_mutex_);
    last_error_output_ = error;
    std::cerr << "DuplexAudioCapture Output Error: " << error << std::endl;
}

void DuplexAudioCapture::onInputAudio(const float* audio_data, size_t frames, const AudioConfig& config) {
    if (should_stop_ || state_ != DuplexState::RUNNING) {
        return;
    }
    
    updateStats(true, frames);
    
    // Прямая запись в файл
    if (input_file_.is_open()) {
        writeWavData(input_file_, audio_data, frames, config, input_data_size_written_);
    }
}

void DuplexAudioCapture::onOutputAudio(const float* audio_data, size_t frames, const AudioConfig& config) {
    if (should_stop_ || state_ != DuplexState::RUNNING) {
        return;
    }
    
    updateStats(false, frames);
    
    // Прямая запись в файл
    if (output_file_.is_open()) {
        writeWavData(output_file_, audio_data, frames, config, output_data_size_written_);
    }
}

DuplexAudioCapture::WavHeader DuplexAudioCapture::createWavHeader(const AudioConfig& config, uint32_t data_size) {
    WavHeader header{};
    
    // RIFF header
    memcpy(header.riff, "RIFF", 4);
    header.chunk_size = 36 + data_size;
    memcpy(header.wave, "WAVE", 4);
    
    // fmt chunk
    memcpy(header.fmt, "fmt ", 4);
    header.fmt_chunk_size = 16;
    header.audio_format = 1; // PCM
    header.channels = config.channels;
    header.sample_rate = config.sample_rate;
    header.bits_per_sample = 16;
    header.byte_rate = config.sample_rate * config.channels * (header.bits_per_sample / 8);
    header.block_align = config.channels * (header.bits_per_sample / 8);
    
    // data chunk
    memcpy(header.data, "data", 4);
    header.data_size = data_size;
    
    return header;
}

void DuplexAudioCapture::writeWavHeader(std::ofstream& file, const WavHeader& header) {
    file.write(reinterpret_cast<const char*>(&header), sizeof(WavHeader));
}

void DuplexAudioCapture::updateWavHeader(std::ofstream& file, const WavHeader& header) {
    auto current_pos = file.tellp();
    file.seekp(0);
    writeWavHeader(file, header);
    file.seekp(current_pos);
}

// Методы для работы с микшером
AudioMixer::MixerStats DuplexAudioCapture::getMixerStats() const {
    if (audio_mixer_) {
        return audio_mixer_->getStats();
    }
    return AudioMixer::MixerStats{};
}

void DuplexAudioCapture::resetMixerStats() {
    if (audio_mixer_) {
        audio_mixer_->resetStats();
    }
}

std::vector<float> DuplexAudioCapture::getMixedAudioChunk() const {
    if (audio_mixer_) {
        return audio_mixer_->getMixedAudioChunk();
    }
    return std::vector<float>{};
}

bool DuplexAudioCapture::postProcessMixing() {
    if (!config_.enable_mixer || !audio_mixer_ || config_.mixed_output_file.empty()) {
        return true; // Микширование не требуется
    }
    
    // Проверяем существование файлов
    bool input_exists = !config_.input_output_file.empty();
    bool output_exists = !config_.output_output_file.empty();
    
    if (!input_exists && !output_exists) {
        setError("No audio files available for mixing");
        return false;
    }
    
    std::cout << "Starting post-processing audio mixing..." << std::endl;
    
    // Инициализация микшера для постобработки
    MixerConfig mixer_config;
    AudioConfig input_audio_config = AudioConfig::fromFormat(config_.input_format);
    AudioConfig output_audio_config = AudioConfig::fromFormat(config_.output_format);
    
    mixer_config.sample_rate = input_audio_config.sample_rate;
    mixer_config.channels = 2; // стерео выход
    mixer_config.chunk_duration_ms = input_audio_config.chunk_duration_ms;
    mixer_config.max_gain = 0.8f;
    mixer_config.enable_limiter = true;
    
    if (!audio_mixer_->initialize(mixer_config)) {
        setError("Failed to initialize mixer for post-processing");
        return false;
    }
    
    audio_mixer_->setOutputFile(config_.mixed_output_file);
    audio_mixer_->startMixing();
    
    // Параллельное чтение и микширование файлов по времени
    if (!mixAudioFilesParallel(config_.input_output_file, config_.output_output_file, 
                               input_audio_config, output_audio_config, 
                               input_exists, output_exists)) {
        setError("Failed to process audio files in parallel");
        return false;
    }
    
    audio_mixer_->stopMixing();
    
    std::cout << "Post-processing mixing completed successfully: " << config_.mixed_output_file << std::endl;
    return true;
}

bool DuplexAudioCapture::mixAudioFilesParallel(const std::string& input_file, const std::string& output_file,
                                               const AudioConfig& input_config, const AudioConfig& output_config,
                                               bool input_exists, bool output_exists) {
    // Анализируем RMS громкость каждого файла
    float input_rms = 0.0f;
    float output_rms = 0.0f;
    
    if (input_exists) {
        input_rms = calculateFileRMS(input_file, input_config);
        std::cout << "Input file RMS: " << input_rms << std::endl;
    }
    
    if (output_exists) {
        output_rms = calculateFileRMS(output_file, output_config);
        std::cout << "Output file RMS: " << output_rms << std::endl;
    }
    
    // Определяем целевую громкость (среднее или максимум)
    float target_rms = 0.0f;
    if (input_exists && output_exists) {
        target_rms = (input_rms + output_rms) / 2.0f; // Среднее значение
    } else if (input_exists) {
        target_rms = input_rms;
    } else if (output_exists) {
        target_rms = output_rms;
    }
    
    // Защита от слишком тихих файлов
    if (target_rms < 0.01f) {
        target_rms = 0.1f; // Минимальная целевая громкость
    }
    
    std::cout << "Target RMS: " << target_rms << std::endl;
    
    // Открываем файлы для чтения
    std::ifstream input_stream, output_stream;
    
    if (input_exists) {
        input_stream.open(input_file, std::ios::binary);
        if (!input_stream.is_open()) {
            setError("Cannot open input audio file: " + input_file);
            return false;
        }
        // Пропускаем WAV заголовок
        input_stream.seekg(44);
    }
    
    if (output_exists) {
        output_stream.open(output_file, std::ios::binary);
        if (!output_stream.is_open()) {
            setError("Cannot open output audio file: " + output_file);
            return false;
        }
        // Пропускаем WAV заголовок
        output_stream.seekg(44);
    }
    
    const size_t chunk_size = input_config.sample_rate * input_config.channels * (input_config.chunk_duration_ms / 1000.0f);
    std::vector<int16_t> input_pcm_data(chunk_size);
    std::vector<int16_t> output_pcm_data(chunk_size);
    std::vector<float> input_float_data(chunk_size);
    std::vector<float> output_float_data(chunk_size);
    
    bool input_active = input_exists;
    bool output_active = output_exists;
    
    // Читаем и микшируем чанки параллельно
    while (input_active || output_active) {
        // Читаем чанк из входного файла
        size_t input_frames_read = 0;
        if (input_active) {
            input_stream.read(reinterpret_cast<char*>(input_pcm_data.data()), input_pcm_data.size() * sizeof(int16_t));
            size_t input_samples_read = input_stream.gcount() / sizeof(int16_t);
            input_frames_read = input_samples_read / input_config.channels;
            
            if (input_frames_read == 0) {
                input_active = false;
                // Заполняем тишиной
                std::fill(input_float_data.begin(), input_float_data.end(), 0.0f);
                input_frames_read = chunk_size / input_config.channels;
            } else {
                // Конвертируем int16_t в float
                for (size_t i = 0; i < input_samples_read; ++i) {
                    input_float_data[i] = static_cast<float>(input_pcm_data[i]) / 32767.0f;
                }
                // Заполняем остаток тишиной если нужно
                for (size_t i = input_samples_read; i < chunk_size; ++i) {
                    input_float_data[i] = 0.0f;
                }
                
                // Применяем нормализацию громкости
                if (input_rms > 0.0f) {
                    applyGainNormalization(input_float_data, target_rms, input_rms);
                }
            }
        } else {
            // Входной файл закончился, заполняем тишиной
            std::fill(input_float_data.begin(), input_float_data.end(), 0.0f);
            input_frames_read = chunk_size / input_config.channels;
        }
        
        // Читаем чанк из выходного файла
        size_t output_frames_read = 0;
        if (output_active) {
            output_stream.read(reinterpret_cast<char*>(output_pcm_data.data()), output_pcm_data.size() * sizeof(int16_t));
            size_t output_samples_read = output_stream.gcount() / sizeof(int16_t);
            output_frames_read = output_samples_read / output_config.channels;
            
            if (output_frames_read == 0) {
                output_active = false;
                // Заполняем тишиной
                std::fill(output_float_data.begin(), output_float_data.end(), 0.0f);
                output_frames_read = chunk_size / output_config.channels;
            } else {
                // Конвертируем int16_t в float
                for (size_t i = 0; i < output_samples_read; ++i) {
                    output_float_data[i] = static_cast<float>(output_pcm_data[i]) / 32767.0f;
                }
                // Заполняем остаток тишиной если нужно
                for (size_t i = output_samples_read; i < chunk_size; ++i) {
                    output_float_data[i] = 0.0f;
                }
                
                // Применяем нормализацию громкости
                if (output_rms > 0.0f) {
                    applyGainNormalization(output_float_data, target_rms, output_rms);
                }
            }
        } else {
            // Выходной файл закончился, заполняем тишиной
            std::fill(output_float_data.begin(), output_float_data.end(), 0.0f);
            output_frames_read = chunk_size / output_config.channels;
        }
        
        // Определяем минимальное количество фреймов для обработки
        size_t frames_to_process = std::min(input_frames_read, output_frames_read);
        
        if (frames_to_process > 0) {
            // Добавляем оба источника в микшер одновременно
            audio_mixer_->addAudioSource(input_float_data.data(), frames_to_process, input_config);
            audio_mixer_->addAudioSource(output_float_data.data(), frames_to_process, output_config);
            audio_mixer_->processMixedAudio();
        }
        
        // Если оба файла закончились, выходим из цикла
        if (!input_active && !output_active) {
            break;
        }
    }
    
    return true;
}

bool DuplexAudioCapture::mixAudioFile(const std::string& filename, const AudioConfig& config, bool /*is_input*/) {
    std::ifstream file(filename, std::ios::binary);
    if (!file.is_open()) {
        setError("Cannot open audio file: " + filename);
        return false;
    }
    
    // Пропускаем WAV заголовок (44 байта)
    file.seekg(44);
    
    const size_t chunk_size = config.sample_rate * config.channels * (config.chunk_duration_ms / 1000.0f);
    std::vector<int16_t> pcm_data(chunk_size);
    std::vector<float> float_data(chunk_size);
    
    while (file.read(reinterpret_cast<char*>(pcm_data.data()), pcm_data.size() * sizeof(int16_t))) {
        size_t samples_read = file.gcount() / sizeof(int16_t);
        size_t frames_read = samples_read / config.channels;
        
        // Конвертация int16_t в float
        for (size_t i = 0; i < samples_read; ++i) {
            float_data[i] = static_cast<float>(pcm_data[i]) / 32767.0f;
        }
        
        // Добавляем в микшер
        audio_mixer_->addAudioSource(float_data.data(), frames_read, config);
        audio_mixer_->processMixedAudio();
    }
    
    return true;
}

float DuplexAudioCapture::calculateFileRMS(const std::string& filename, const AudioConfig& config) {
    std::ifstream file(filename, std::ios::binary);
    if (!file.is_open()) {
        return 0.0f;
    }
    
    // Пропускаем WAV заголовок
    file.seekg(44);
    
    const size_t chunk_size = config.sample_rate * config.channels * (config.chunk_duration_ms / 1000.0f);
    std::vector<int16_t> pcm_data(chunk_size);
    std::vector<float> float_data(chunk_size);
    
    double sum_squares = 0.0;
    size_t total_samples = 0;
    
    while (file.read(reinterpret_cast<char*>(pcm_data.data()), pcm_data.size() * sizeof(int16_t))) {
        size_t samples_read = file.gcount() / sizeof(int16_t);
        
        // Конвертация int16_t в float и вычисление суммы квадратов
        for (size_t i = 0; i < samples_read; ++i) {
            float sample = static_cast<float>(pcm_data[i]) / 32767.0f;
            float_data[i] = sample;
            sum_squares += sample * sample;
        }
        
        total_samples += samples_read;
    }
    
    if (total_samples == 0) {
        return 0.0f;
    }
    
    // Вычисляем RMS (Root Mean Square)
    float rms = std::sqrt(sum_squares / total_samples);
    
    // Защита от слишком низких значений
    if (rms < 0.001f) {
        rms = 0.001f;
    }
    
    return rms;
}

void DuplexAudioCapture::applyGainNormalization(std::vector<float>& audio_data, float target_rms, float current_rms) {
    if (current_rms <= 0.0f) {
        return; // Защита от деления на ноль
    }
    
    // Вычисляем коэффициент усиления
    float gain_factor = target_rms / current_rms;
    
    // Ограничиваем коэффициент чтобы избежать чрезмерного усиления
    if (gain_factor > 10.0f) {
        gain_factor = 10.0f;
    }
    if (gain_factor < 0.1f) {
        gain_factor = 0.1f;
    }
    
    // Применяем усиление к каждому сэмплу
    for (float& sample : audio_data) {
        sample *= gain_factor;
        
        // Ограничиваем чтобы избежать клиппинга
        if (sample > 1.0f) sample = 1.0f;
        if (sample < -1.0f) sample = -1.0f;
    }
}
