#include "shared_memory_manager.h"
#include <iostream>
#include <chrono>
#include <cstring>

const char* SharedMemoryManager::SEGMENT_NAME = "AudioSummarizerSegment";
const char* SharedMemoryManager::AUDIO_QUEUE_NAME = "AudioQueue";

SharedMemoryManager::SharedMemoryManager() 
    : write_index_(0)
    , read_index_(0)
    , chunk_count_(0)
    , buffer_size_(0)
    , is_initialized_(false) {
}

SharedMemoryManager::~SharedMemoryManager() {
    cleanup();
}

bool SharedMemoryManager::initialize(size_t buffer_size_mb) {
    if (is_initialized_) {
        return true;
    }
    
    buffer_size_ = buffer_size_mb * 1024 * 1024;
    
    try {
        // Remove existing shared memory segment if it exists
        bip::shared_memory_object::remove(SEGMENT_NAME);
        
        // Create new shared memory segment
        segment_ = bip::managed_shared_memory(bip::create_only, SEGMENT_NAME, buffer_size_);
        
        // Initialize ring buffer indices
        write_index_.store(0);
        read_index_.store(0);
        chunk_count_.store(0);
        
        is_initialized_ = true;
        std::cout << "Shared memory initialized: " << buffer_size_mb << "MB" << std::endl;
        return true;
        
    } catch (const std::exception& e) {
        std::cerr << "Failed to initialize shared memory: " << e.what() << std::endl;
        return false;
    }
}

void SharedMemoryManager::cleanup() {
    if (is_initialized_) {
        try {
            bip::shared_memory_object::remove(SEGMENT_NAME);
        } catch (const std::exception& e) {
            std::cerr << "Error cleaning up shared memory: " << e.what() << std::endl;
        }
        is_initialized_ = false;
    }
}

size_t SharedMemoryManager::calculateChunkSize(size_t frame_count, size_t channels) const {
    return CHUNK_HEADER_SIZE + (frame_count * channels * sizeof(float));
}

void* SharedMemoryManager::allocateChunk(size_t size) {
    try {
        return segment_.allocate(size);
    } catch (const std::exception& e) {
        std::cerr << "Failed to allocate chunk: " << e.what() << std::endl;
        return nullptr;
    }
}

void SharedMemoryManager::deallocateChunk(void* ptr) {
    try {
        segment_.deallocate(ptr);
    } catch (const std::exception& e) {
        std::cerr << "Failed to deallocate chunk: " << e.what() << std::endl;
    }
}

bool SharedMemoryManager::writeAudioData(const float* audio_data, size_t frame_count, 
                                        size_t sample_rate, size_t channels) {
    if (!is_initialized_) {
        std::cerr << "Shared memory not initialized" << std::endl;
        return false;
    }
    
    size_t chunk_size = calculateChunkSize(frame_count, channels);
    
    bip::scoped_lock<bip::interprocess_mutex> lock(mutex_);
    
    // Check if we have space in the ring buffer
    if (chunk_count_.load() >= MAX_CHUNKS) {
        // Buffer is full, overwrite oldest chunk
        size_t old_read_index = read_index_.load();
        read_index_.store((old_read_index + 1) % MAX_CHUNKS);
        chunk_count_.store(chunk_count_.load() - 1);
    }
    
    // Allocate memory for the chunk
    AudioChunk* chunk = static_cast<AudioChunk*>(allocateChunk(chunk_size));
    if (!chunk) {
        return false;
    }
    
    // Fill chunk header
    chunk->timestamp = std::chrono::duration_cast<std::chrono::duration<double>>(
        std::chrono::high_resolution_clock::now().time_since_epoch()).count();
    chunk->sample_rate = sample_rate;
    chunk->channels = channels;
    chunk->frame_count = frame_count;
    
    // Copy audio data
    std::memcpy(chunk->audio_data, audio_data, frame_count * channels * sizeof(float));
    
    // Update write index
    size_t current_write_index = write_index_.load();
    write_index_.store((current_write_index + 1) % MAX_CHUNKS);
    chunk_count_.store(chunk_count_.load() + 1);
    
    // Notify waiting readers
    condition_.notify_all();
    
    return true;
}

bool SharedMemoryManager::readAudioData(AudioChunk** chunk) {
    if (!is_initialized_) {
        std::cerr << "Shared memory not initialized" << std::endl;
        return false;
    }
    
    bip::scoped_lock<bip::interprocess_mutex> lock(mutex_);
    
    // Wait for data to become available
    while (chunk_count_.load() == 0) {
        condition_.wait(lock);
    }
    
    // Get chunk at read index
    size_t current_read_index = read_index_.load();
    *chunk = reinterpret_cast<AudioChunk*>(segment_.get_address() + 
                                          (current_read_index * sizeof(AudioChunk)));
    
    return true;
}

void SharedMemoryManager::releaseAudioChunk(AudioChunk* chunk) {
    bip::scoped_lock<bip::interprocess_mutex> lock(mutex_);
    
    // Update read index
    size_t current_read_index = read_index_.load();
    read_index_.store((current_read_index + 1) % MAX_CHUNKS);
    chunk_count_.store(chunk_count_.load() - 1);
    
    // Deallocate the chunk
    deallocateChunk(chunk);
}

size_t SharedMemoryManager::getAvailableChunks() const {
    return chunk_count_.load();
}

size_t SharedMemoryManager::getBufferSize() const {
    return buffer_size_;
}
