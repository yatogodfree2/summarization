#ifndef AUDIO_PROCESSOR_H
#define AUDIO_PROCESSOR_H

#include <vector>
#include <string>
#include <memory>
#include <thread>
#include <atomic>
#include <mutex>
#include <fstream>
#include "audio_capture.h"
#include "shared_memory_manager.h"

class AudioProcessor {
public:
    AudioProcessor();
    ~AudioProcessor();
    
    bool initialize(size_t shared_memory_mb = 100);
    void startProcessing();
    void stopProcessing();
    
    void setOutputFile(const std::string& filename);
    void setAudioFormat(AudioFormat format);
    
    // Statistics
    size_t getProcessedChunks() const;
    double getProcessingTime() const;
    
public:
    std::unique_ptr<AudioCapture> audioCapture_;
    
private:
    std::unique_ptr<SharedMemoryManager> sharedMemory_;
    
    std::string outputFile_;
    std::ofstream audioFile_;
    std::atomic<bool> isProcessing_;
    std::thread processingThread_;
    mutable std::mutex statsMutex_;
    
    AudioFormat currentFormat_;
    size_t processedChunks_;
    double totalProcessingTime_;
    
    static const size_t STATS_UPDATE_INTERVAL = 100;
    
    void audioCallback(const float* audio_data, size_t frame_count, const AudioConfig& config);
    void processingLoop();
    void saveAudioChunk(const float* audio_data, size_t frame_count, const AudioConfig& config);
    void updateWavHeader();
    void updateStats(double processing_time);
    void printStats();
};

#endif // AUDIO_PROCESSOR_H