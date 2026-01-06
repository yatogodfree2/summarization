#include "audio_capture.h"
#include <iostream>
#include <chrono>
#include <cstring>
#include <pulse/error.h>
#include <pulse/context.h>
#include <pulse/introspect.h>

const int AudioCapture::MAX_RECONNECT_ATTEMPTS = 3;
const int AudioCapture::RECONNECT_DELAY_MS = 1000;

AudioConfig AudioConfig::fromFormat(AudioFormat format) {
    AudioConfig config;
    config.format = format;
    
    switch (format) {
        case AudioFormat::MONO_16K:
            config.sample_rate = 16000;
            config.channels = 1;
            config.chunk_duration_ms = 500;
            break;
        case AudioFormat::STEREO_44K:
            config.sample_rate = 44100;
            config.channels = 2;
            config.chunk_duration_ms = 500;
            break;
    }
    
    return config;
}

AudioCapture::AudioCapture() 
    : handle_(nullptr)
    , isRunning_(false)
    , shouldStop_(false)
    , reconnectAttempts_(0)
    , config_(AudioConfig::fromFormat(AudioFormat::MONO_16K)) {
}

AudioCapture::~AudioCapture() {
    stopCapture();
}

bool AudioCapture::initialize(AudioFormat format) {
    config_ = AudioConfig::fromFormat(format);
    
    // Don't auto-select source - let user select it manually
    // This allows proper source selection via selectSource()
    
    return true;
}

std::vector<std::string> AudioCapture::getAvailableSources() {
    std::vector<std::string> sources;
    
    pa_mainloop* mainloop = pa_mainloop_new();
    if (!mainloop) return sources;
    
    pa_context* context = pa_context_new(pa_mainloop_get_api(mainloop), "AudioCapture");
    if (!context) {
        pa_mainloop_free(mainloop);
        return sources;
    }
    
    if (pa_context_connect(context, nullptr, PA_CONTEXT_NOFLAGS, nullptr) < 0) {
        pa_context_unref(context);
        pa_mainloop_free(mainloop);
        return sources;
    }
    
    // Wait for context to be ready
    while (pa_context_get_state(context) != PA_CONTEXT_READY) {
        pa_mainloop_iterate(mainloop, 1, nullptr);
        if (pa_context_get_state(context) == PA_CONTEXT_FAILED) {
            pa_context_disconnect(context);
            pa_context_unref(context);
            pa_mainloop_free(mainloop);
            return sources;
        }
    }
    
    pa_operation* op = pa_context_get_source_info_list(context, 
        [](pa_context *c, const pa_source_info *i, int eol, void *userdata) {
            if (!eol && i) {
                auto* sources = static_cast<std::vector<std::string>*>(userdata);
                // Use description for user-friendly display, but store name for connection
                std::string display_name = i->description;
                if (display_name.empty()) {
                    display_name = i->name;
                }
                sources->push_back(display_name);
            }
        }, &sources);
    
    if (op) {
        while (pa_operation_get_state(op) == PA_OPERATION_RUNNING) {
            pa_mainloop_iterate(mainloop, 1, nullptr);
        }
        pa_operation_unref(op);
    }
    
    pa_context_disconnect(context);
    pa_context_unref(context);
    pa_mainloop_free(mainloop);
    
    return sources;
}

std::string AudioCapture::getSourceNameByIndex(int index) {
    std::vector<std::string> names;
    
    pa_mainloop* mainloop = pa_mainloop_new();
    if (!mainloop) return "";
    
    pa_context* context = pa_context_new(pa_mainloop_get_api(mainloop), "AudioCapture");
    if (!context) {
        pa_mainloop_free(mainloop);
        return "";
    }
    
    if (pa_context_connect(context, nullptr, PA_CONTEXT_NOFLAGS, nullptr) < 0) {
        pa_context_unref(context);
        pa_mainloop_free(mainloop);
        return "";
    }
    
    // Wait for context to be ready
    while (pa_context_get_state(context) != PA_CONTEXT_READY) {
        pa_mainloop_iterate(mainloop, 1, nullptr);
        if (pa_context_get_state(context) == PA_CONTEXT_FAILED) {
            pa_context_disconnect(context);
            pa_context_unref(context);
            pa_mainloop_free(mainloop);
            return "";
        }
    }
    
    pa_operation* op = pa_context_get_source_info_list(context, 
        [](pa_context *c, const pa_source_info *i, int eol, void *userdata) {
            if (!eol && i) {
                auto* names = static_cast<std::vector<std::string>*>(userdata);
                // Store actual device names for connection
                names->push_back(i->name);
            }
        }, &names);
    
    if (op) {
        while (pa_operation_get_state(op) == PA_OPERATION_RUNNING) {
            pa_mainloop_iterate(mainloop, 1, nullptr);
        }
        pa_operation_unref(op);
    }
    
    pa_context_disconnect(context);
    pa_context_unref(context);
    pa_mainloop_free(mainloop);
    
    if (index >= 0 && index < static_cast<int>(names.size())) {
        return names[index];
    }
    
    return "";
}

bool AudioCapture::selectSource(const std::string& source_name) {
    if (isRunning_) {
        setError("Cannot change source while capture is running");
        return false;
    }
    
    currentSource_ = source_name;
    return true;
}

std::string AudioCapture::getCurrentSource() const {
    return currentSource_;
}

bool AudioCapture::connectToSource(const std::string& source_name) {
    if (handle_) {
        pa_simple_free(handle_);
        handle_ = nullptr;
    }
    
    pa_sample_spec ss;
    ss.format = PA_SAMPLE_FLOAT32LE;
    ss.rate = config_.sample_rate;
    ss.channels = config_.channels;
    
    pa_buffer_attr attr;
    attr.fragsize = pa_bytes_per_second(&ss) * config_.chunk_duration_ms / 1000;
    attr.maxlength = attr.fragsize * 2;
    attr.minreq = attr.fragsize / 4;
    attr.prebuf = attr.fragsize / 4;
    attr.tlength = attr.fragsize;
    
    int error = 0;
    handle_ = pa_simple_new(nullptr, "AudioSummarizer", PA_STREAM_RECORD, 
                           source_name.c_str(), "Audio Capture", &ss, nullptr, &attr, &error);
    
    if (!handle_) {
        setError("Failed to connect to audio source: " + std::string(pa_strerror(error)));
        return false;
    }
    
    reconnectAttempts_ = 0;
    return true;
}

void AudioCapture::disconnect() {
    if (handle_) {
        pa_simple_free(handle_);
        handle_ = nullptr;
    }
}

bool AudioCapture::reconnect() {
    if (reconnectAttempts_ >= MAX_RECONNECT_ATTEMPTS) {
        setError("Max reconnect attempts reached. Unable to connect to audio source.");
        return false;
    }
    
    reconnectAttempts_++;
    std::this_thread::sleep_for(std::chrono::milliseconds(RECONNECT_DELAY_MS));
    
    return connectToSource(currentSource_);
}

void AudioCapture::setError(const std::string& error) {
    std::lock_guard<std::mutex> lock(callbackMutex_);
    lastError_ = error;
    std::cerr << "AudioCapture Error: " << error << std::endl;
}

void AudioCapture::startCapture() {
    if (isRunning_) {
        setError("Capture is already running");
        return;
    }
    
    if (currentSource_.empty()) {
        setError("No audio source selected");
        return;
    }
    
    if (!connectToSource(currentSource_)) {
        return;
    }
    
    shouldStop_ = false;
    isRunning_ = true;
    captureThread_ = std::thread(&AudioCapture::captureLoop, this);
}

void AudioCapture::stopCapture() {
    if (!isRunning_) {
        return;
    }
    
    shouldStop_ = true;
    if (captureThread_.joinable()) {
        captureThread_.join();
    }
    
    disconnect();
    isRunning_ = false;
}

void AudioCapture::setAudioCallback(std::function<void(const float*, size_t, const AudioConfig&)> callback) {
    std::lock_guard<std::mutex> lock(callbackMutex_);
    audioCallback_ = callback;
}

bool AudioCapture::isRunning() const {
    return isRunning_;
}

std::string AudioCapture::getLastError() const {
    std::lock_guard<std::mutex> lock(callbackMutex_);
    return lastError_;
}

void AudioCapture::captureLoop() {
    const size_t frames_per_chunk = (config_.sample_rate * config_.chunk_duration_ms) / 1000;
    const size_t buffer_size = frames_per_chunk * config_.channels * sizeof(float);
    
    std::vector<float> audio_buffer(frames_per_chunk * config_.channels);
    
    while (!shouldStop_ && isRunning_) {
        int error = 0;
        int result = pa_simple_read(handle_, audio_buffer.data(), buffer_size, &error);
        
        if (result < 0) {
            setError("Audio read error: " + std::string(pa_strerror(error)));
            
            if (!reconnect()) {
                isRunning_ = false;
                return;
            }
            continue;
        }
        
        // Process audio chunk
        processAudioChunk(audio_buffer.data(), frames_per_chunk);
    }
}

void AudioCapture::processAudioChunk(const void* input_buffer, size_t input_frames) {
    std::lock_guard<std::mutex> lock(callbackMutex_);
    if (audioCallback_) {
        const float* audio_data = static_cast<const float*>(input_buffer);
        audioCallback_(audio_data, input_frames, config_);
    }
}
