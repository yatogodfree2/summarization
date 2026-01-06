#ifndef SHARED_MEMORY_MANAGER_H
#define SHARED_MEMORY_MANAGER_H

#include <boost/interprocess/managed_shared_memory.hpp>
#include <boost/interprocess/sync/interprocess_mutex.hpp>
#include <boost/interprocess/sync/interprocess_condition.hpp>
#include <boost/interprocess/sync/scoped_lock.hpp>
#include <vector>
#include <string>
#include <atomic>

namespace bip = boost::interprocess;

struct AudioChunk {
    double timestamp;
    size_t sample_rate;
    size_t channels;
    size_t frame_count;
    char audio_data[0];  // Flexible array member
};

class SharedMemoryManager {
public:
    SharedMemoryManager();
    ~SharedMemoryManager();
    
    bool initialize(size_t buffer_size_mb = 100);
    void cleanup();
    
    bool writeAudioData(const float* audio_data, size_t frame_count, 
                       size_t sample_rate, size_t channels);
    bool readAudioData(AudioChunk** chunk);
    void releaseAudioChunk(AudioChunk* chunk);
    
    size_t getAvailableChunks() const;
    size_t getBufferSize() const;
    
private:
    static const char* SEGMENT_NAME;
    static const char* AUDIO_QUEUE_NAME;
    static const size_t MAX_CHUNKS = 1000;
    static const size_t CHUNK_HEADER_SIZE = sizeof(AudioChunk);
    
    bip::managed_shared_memory segment_;
    bip::interprocess_mutex mutex_;
    bip::interprocess_condition condition_;
    
    // Ring buffer indices
    std::atomic<size_t> write_index_;
    std::atomic<size_t> read_index_;
    std::atomic<size_t> chunk_count_;
    
    size_t buffer_size_;
    bool is_initialized_;
    
    size_t calculateChunkSize(size_t frame_count, size_t channels) const;
    void* allocateChunk(size_t size);
    void deallocateChunk(void* ptr);
};

#endif // SHARED_MEMORY_MANAGER_H
