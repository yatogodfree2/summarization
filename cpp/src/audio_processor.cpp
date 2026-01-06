#include "audio_processor.h"
#include <iostream>
#include <chrono>
#include <iomanip>

AudioProcessor::AudioProcessor() 
    : isProcessing_(false)
    , currentFormat_(AudioFormat::MONO_16K)
    , processedChunks_(0)
    , totalProcessingTime_(0.0) {
    
    audioCapture_ = std::make_unique<AudioCapture>();
    sharedMemory_ = std::make_unique<SharedMemoryManager>();
}

AudioProcessor::~AudioProcessor() {
    stopProcessing();
}

bool AudioProcessor::initialize(size_t shared_memory_mb) {
    if (!sharedMemory_->initialize(shared_memory_mb)) {
        std::cerr << "Failed to initialize shared memory" << std::endl;
        return false;
    }
    
    if (!audioCapture_->initialize(currentFormat_)) {
        std::cerr << "Failed to initialize audio capture" << std::endl;
        return false;
    }
    
    audioCapture_->setAudioCallback([this](const float* audio_data, size_t frame_count, const AudioConfig& config) {
        audioCallback(audio_data, frame_count, config);
    });
    
    return true;
}

void AudioProcessor::setAudioFormat(AudioFormat format) {
    currentFormat_ = format;
}

void AudioProcessor::setOutputFile(const std::string& filename) {
    outputFile_ = filename;
}

void AudioProcessor::startProcessing() {
    if (isProcessing_) {
        std::cout << "Processing is already running" << std::endl;
        return;
    }
    
    if (!outputFile_.empty()) {
        audioFile_.open(outputFile_, std::ios::binary);
        if (!audioFile_.is_open()) {
            std::cerr << "Failed to open output file: " << outputFile_ << std::endl;
            perror("Error details");
            return;
        } else {
            std::cout << "Successfully opened output file: " << outputFile_ << std::endl;
        }
    }
    
    processedChunks_ = 0;
    totalProcessingTime_ = 0.0;
    isProcessing_ = true;
    
    audioCapture_->startCapture();
    processingThread_ = std::thread(&AudioProcessor::processingLoop, this);
    
    std::cout << "Audio processing started" << std::endl;
    std::cout << "Format: " << (currentFormat_ == AudioFormat::MONO_16K ? "16kHz Mono" : "44.1kHz Stereo") << std::endl;
    std::cout << "Output file: " << (outputFile_.empty() ? "None" : outputFile_) << std::endl;
}

void AudioProcessor::stopProcessing() {
    if (!isProcessing_) {
        return;
    }
    
    isProcessing_ = false;
    
    if (audioCapture_) {
        audioCapture_->stopCapture();
    }
    
    if (processingThread_.joinable()) {
        processingThread_.join();
    }
    
    if (audioFile_.is_open()) {
        updateWavHeader();
        audioFile_.close();
    }
    
    printStats();
    std::cout << "Audio processing stopped" << std::endl;
}

void AudioProcessor::audioCallback(const float* audio_data, size_t frame_count, const AudioConfig& config) {
    auto start_time = std::chrono::high_resolution_clock::now();
    
    // Debug: Check if we're receiving audio data
    static int callback_count = 0;
    callback_count++;
    if (callback_count % 10 == 0) {
        std::cout << "Audio callback #" << callback_count << ", frames: " << frame_count << std::endl;
    }
    
    // Write to shared memory
    sharedMemory_->writeAudioData(audio_data, frame_count, config.sample_rate, config.channels);
    
    // Save to file if specified
    if (audioFile_.is_open()) {
        saveAudioChunk(audio_data, frame_count, config);
        if (callback_count % 10 == 0) {
            std::cout << "Saved audio chunk to file" << std::endl;
        }
    }
    
    auto end_time = std::chrono::high_resolution_clock::now();
    auto duration = std::chrono::duration_cast<std::chrono::microseconds>(end_time - start_time);
    updateStats(duration.count() / 1000.0); // Convert to milliseconds
}

void AudioProcessor::processingLoop() {
    while (isProcessing_) {
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
        
        // Print stats periodically
        if (processedChunks_ % STATS_UPDATE_INTERVAL == 0 && processedChunks_ > 0) {
            printStats();
        }
    }
}

void AudioProcessor::saveAudioChunk(const float* audio_data, size_t frame_count, const AudioConfig& config) {
    // Write WAV header if this is the first chunk
    if (processedChunks_ == 0) {
        // Simple WAV header
        uint32_t sample_rate = config.sample_rate;
        uint16_t channels = config.channels;
        uint32_t byte_rate = sample_rate * channels * sizeof(float);
        uint16_t block_align = channels * sizeof(float);
        uint16_t bits_per_sample = sizeof(float) * 8;
        
        audioFile_.write("RIFF", 4);
        uint32_t file_size = 36 + frame_count * config.channels * sizeof(float); // Will be updated later
        audioFile_.write(reinterpret_cast<const char*>(&file_size), 4);
        audioFile_.write("WAVE", 4);
        audioFile_.write("fmt ", 4);
        uint32_t fmt_size = 16;
        audioFile_.write(reinterpret_cast<const char*>(&fmt_size), 4);
        uint16_t format = 3; // IEEE float
        audioFile_.write(reinterpret_cast<const char*>(&format), 2);
        audioFile_.write(reinterpret_cast<const char*>(&channels), 2);
        audioFile_.write(reinterpret_cast<const char*>(&sample_rate), 4);
        audioFile_.write(reinterpret_cast<const char*>(&byte_rate), 4);
        audioFile_.write(reinterpret_cast<const char*>(&block_align), 2);
        audioFile_.write(reinterpret_cast<const char*>(&bits_per_sample), 2);
        audioFile_.write("data", 4);
        uint32_t data_size = frame_count * config.channels * sizeof(float); // Will be updated later
        audioFile_.write(reinterpret_cast<const char*>(&data_size), 4);
    }
    
    // Write audio data
    audioFile_.write(reinterpret_cast<const char*>(audio_data), frame_count * config.channels * sizeof(float));
}

void AudioProcessor::updateWavHeader() {
    if (!audioFile_.is_open()) return;
    
    // Get current file size
    audioFile_.seekp(0, std::ios::end);
    uint32_t file_size = audioFile_.tellp();
    uint32_t data_size = file_size - 44; // 44 bytes for WAV header
    
    // Update file size in RIFF header
    audioFile_.seekp(4);
    audioFile_.write(reinterpret_cast<const char*>(&file_size), 4);
    
    // Update data size
    audioFile_.seekp(40);
    audioFile_.write(reinterpret_cast<const char*>(&data_size), 4);
    
    audioFile_.seekp(0, std::ios::end); // Return to end
}

void AudioProcessor::updateStats(double processing_time) {
    std::lock_guard<std::mutex> lock(statsMutex_);
    processedChunks_++;
    totalProcessingTime_ += processing_time;
}

void AudioProcessor::printStats() {
    std::lock_guard<std::mutex> lock(statsMutex_);
    
    double avg_processing_time = processedChunks_ > 0 ? totalProcessingTime_ / processedChunks_ : 0.0;
    size_t available_chunks = sharedMemory_->getAvailableChunks();
    
    std::cout << "\r=== Stats ===" << std::endl;
    std::cout << "Processed chunks: " << processedChunks_ << std::endl;
    std::cout << "Avg processing time: " << std::fixed << std::setprecision(2) << avg_processing_time << "ms" << std::endl;
    std::cout << "Available chunks in shared memory: " << available_chunks << std::endl;
    std::cout << "Shared memory buffer: " << (sharedMemory_->getBufferSize() / (1024 * 1024)) << "MB" << std::endl;
    std::cout << std::flush;
}

size_t AudioProcessor::getProcessedChunks() const {
    std::lock_guard<std::mutex> lock(statsMutex_);
    return processedChunks_;
}

double AudioProcessor::getProcessingTime() const {
    std::lock_guard<std::mutex> lock(statsMutex_);
    return totalProcessingTime_;
}
