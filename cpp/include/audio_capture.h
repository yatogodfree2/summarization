#ifndef AUDIO_CAPTURE_H
#define AUDIO_CAPTURE_H

#include <pulse/simple.h>
#include <pulse/error.h>
#include <pulse/proplist.h>
#include <pulse/mainloop.h>
#include <string>
#include <functional>
#include <thread>
#include <atomic>
#include <mutex>
#include <vector>

enum class AudioFormat {
    MONO_16K = 0,    // 16kHz mono
    STEREO_44K = 1   // 44.1kHz stereo
};

struct AudioConfig {
    AudioFormat format;
    size_t sample_rate;
    size_t channels;
    size_t chunk_duration_ms;
    
    static AudioConfig fromFormat(AudioFormat format);
};

class AudioCapture {
public:
    AudioCapture();
    ~AudioCapture();
    
    bool initialize(AudioFormat format = AudioFormat::MONO_16K);
    void startCapture();
    void stopCapture();
    void setAudioCallback(std::function<void(const float*, size_t, const AudioConfig&)> callback);
    
    // Audio source management
    std::vector<std::string> getAvailableSources();
    std::string getSourceNameByIndex(int index);
    bool selectSource(const std::string& source_name);
    std::string getCurrentSource() const;
    
    // Status and error handling
    bool isRunning() const;
    std::string getLastError() const;
    
private:
    pa_simple* handle_;
    std::atomic<bool> isRunning_;
    std::atomic<bool> shouldStop_;
    std::thread captureThread_;
    mutable std::mutex callbackMutex_; // Renamed from statsMutex_
    std::function<void(const float*, size_t, const AudioConfig&)> audioCallback_;
    
    AudioConfig config_;
    std::string currentSource_;
    std::string lastError_;
    int reconnectAttempts_;
    
    static const int MAX_RECONNECT_ATTEMPTS;
    static const int RECONNECT_DELAY_MS;
    
    void captureLoop();
    bool connectToSource(const std::string& source_name);
    void disconnect();
    bool reconnect();
    void setError(const std::string& error);
    
    // Audio processing
    std::vector<float> resampleAndConvert(const void* input_buffer, size_t input_frames);
    void processAudioChunk(const void* input_buffer, size_t input_frames);
};

#endif // AUDIO_CAPTURE_H