#include "audio_processor.h"
#include <iostream>
#include <signal.h>
#include <unistd.h>

std::unique_ptr<AudioProcessor> processor;
volatile bool running = true;

void signalHandler(int signal) {
    std::cout << "\nReceived signal " << signal << ", shutting down..." << std::endl;
    running = false;
    if (processor) {
        processor->stopProcessing();
    }
}

void printUsage(const char* program_name) {
    std::cout << "Usage: " << program_name << " [options]" << std::endl;
    std::cout << "Options:" << std::endl;
    std::cout << "  -f, --format FORMAT    Audio format (mono16k, stereo44k) [default: mono16k]" << std::endl;
    std::cout << "  -o, --output FILE      Output WAV file [default: no file output]" << std::endl;
    std::cout << "  -m, --memory SIZE      Shared memory size in MB [default: 100]" << std::endl;
    std::cout << "  -s, --source NUM       Audio source number [default: auto-detect monitor]" << std::endl;
    std::cout << "  -l, --list             List available audio sources" << std::endl;
    std::cout << "  -h, --help             Show this help message" << std::endl;
    std::cout << std::endl;
    std::cout << "Examples:" << std::endl;
    std::cout << "  " << program_name << "                           # Capture 16kHz mono" << std::endl;
    std::cout << "  " << program_name << " -f stereo44k -o output.wav # Capture 44.1kHz stereo to file" << std::endl;
    std::cout << "  " << program_name << " -s 2 -o firefox.wav      # Use source #2" << std::endl;
    std::cout << "  " << program_name << " -l                         # List audio sources" << std::endl;
}

AudioFormat parseFormat(const std::string& format_str) {
    if (format_str == "mono16k" || format_str == "16k") {
        return AudioFormat::MONO_16K;
    } else if (format_str == "stereo44k" || format_str == "44k") {
        return AudioFormat::STEREO_44K;
    } else {
        throw std::invalid_argument("Invalid format: " + format_str);
    }
}

int main(int argc, char* argv[]) {
    // Set up signal handlers
    signal(SIGINT, signalHandler);
    signal(SIGTERM, signalHandler);
    
    AudioFormat format = AudioFormat::MONO_16K;
    std::string output_file;
    size_t shared_memory_mb = 100;
    bool list_sources = false;
    int source_index = -1; // -1 = auto-detect
    
    // Parse command line arguments
    for (int i = 1; i < argc; i++) {
        std::string arg = argv[i];
        
        if (arg == "-h" || arg == "--help") {
            printUsage(argv[0]);
            return 0;
        } else if (arg == "-l" || arg == "--list") {
            list_sources = true;
        } else if (arg == "-f" || arg == "--format") {
            if (i + 1 >= argc) {
                std::cerr << "Error: --format requires a value" << std::endl;
                printUsage(argv[0]);
                return 1;
            }
            try {
                format = parseFormat(argv[++i]);
            } catch (const std::exception& e) {
                std::cerr << "Error: " << e.what() << std::endl;
                printUsage(argv[0]);
                return 1;
            }
        } else if (arg == "-o" || arg == "--output") {
            if (i + 1 >= argc) {
                std::cerr << "Error: --output requires a value" << std::endl;
                printUsage(argv[0]);
                return 1;
            }
            output_file = argv[++i];
        } else if (arg == "-s" || arg == "--source") {
            if (i + 1 >= argc) {
                std::cerr << "Error: --source requires a value" << std::endl;
                printUsage(argv[0]);
                return 1;
            }
            source_index = std::stoi(argv[++i]);
            if (source_index < 1) {
                std::cerr << "Error: Source number must be >= 1" << std::endl;
                return 1;
            }
        } else if (arg == "-m" || arg == "--memory") {
            if (i + 1 >= argc) {
                std::cerr << "Error: --memory requires a value" << std::endl;
                printUsage(argv[0]);
                return 1;
            }
            shared_memory_mb = std::stoul(argv[++i]);
            if (shared_memory_mb < 10 || shared_memory_mb > 1000) {
                std::cerr << "Error: Memory size must be between 10 and 1000 MB" << std::endl;
                return 1;
            }
        } else {
            std::cerr << "Error: Unknown argument: " << arg << std::endl;
            printUsage(argv[0]);
            return 1;
        }
    }
    
    // Create processor
    processor = std::make_unique<AudioProcessor>();
    
    // List audio sources if requested
    if (list_sources) {
        std::cout << "Available audio sources:" << std::endl;
        
        // Create temporary audio capture to list sources
        AudioCapture temp_capture;
        if (temp_capture.initialize(format)) {
            auto sources = temp_capture.getAvailableSources();
            for (size_t i = 0; i < sources.size(); i++) {
                std::cout << "  " << (i + 1) << ". " << sources[i] << std::endl;
            }
            
            if (sources.empty()) {
                std::cout << "  No audio sources found" << std::endl;
                std::cout << "  Make sure PulseAudio/PipeWire is running and pavucontrol is installed" << std::endl;
            } else {
                std::cout << std::endl;
                std::cout << "Note: Use pavucontrol to configure which application's audio to capture" << std::endl;
                std::cout << "      Set the recording device to 'Monitor of <your sound card>'" << std::endl;
                std::cout << "      Or use -s N to select source #N from this list" << std::endl;
            }
        } else {
            std::cerr << "Failed to initialize audio capture" << std::endl;
            return 1;
        }
        
        return 0;
    }
    
    // Initialize processor
    std::cout << "Initializing audio processor..." << std::endl;
    std::cout << "Audio format: " << (format == AudioFormat::MONO_16K ? "16kHz Mono" : "44.1kHz Stereo") << std::endl;
    std::cout << "Shared memory: " << shared_memory_mb << "MB" << std::endl;
    
    // Set configuration BEFORE initialization
    processor->setAudioFormat(format);
    if (!output_file.empty()) {
        processor->setOutputFile(output_file);
    }
    
    if (!processor->initialize(shared_memory_mb)) {
        std::cerr << "Failed to initialize audio processor" << std::endl;
        return 1;
    }
    
    // Select audio source if specified
    if (source_index > 0) {
        auto sources = processor->audioCapture_->getAvailableSources();
        if (source_index > static_cast<int>(sources.size())) {
            std::cerr << "Error: Source index " << source_index << " out of range (1-" << sources.size() << ")" << std::endl;
            return 1;
        }
        
        std::string selected_source_display = sources[source_index - 1];
        std::string selected_source_name = processor->audioCapture_->getSourceNameByIndex(source_index - 1);
        std::cout << "Selecting source #" << source_index << ": " << selected_source_display << std::endl;
        
        if (!processor->audioCapture_->selectSource(selected_source_name)) {
            std::cerr << "Failed to select audio source" << std::endl;
            return 1;
        }
    } else {
        // Auto-select a monitor source if none specified
        auto sources = processor->audioCapture_->getAvailableSources();
        auto source_names = processor->audioCapture_->getAvailableSources(); // We'll need to modify this
        std::string selected_source_display;
        std::string selected_source_name;
        int selected_index = -1;
        
        // Look for Sound Blaster monitor first
        for (size_t i = 0; i < sources.size(); i++) {
            if (sources[i].find("Sound Blaster") != std::string::npos && 
                sources[i].find("Monitor") != std::string::npos) {
                selected_source_display = sources[i];
                selected_index = static_cast<int>(i);
                break;
            }
        }
        
        // Fallback to any monitor
        if (selected_index == -1) {
            for (size_t i = 0; i < sources.size(); i++) {
                if (sources[i].find("Monitor") != std::string::npos) {
                    selected_source_display = sources[i];
                    selected_index = static_cast<int>(i);
                    break;
                }
            }
        }
        
        if (selected_index >= 0) {
            selected_source_name = processor->audioCapture_->getSourceNameByIndex(selected_index);
            std::cout << "Auto-selecting source: " << selected_source_display << std::endl;
            if (!processor->audioCapture_->selectSource(selected_source_name)) {
                std::cerr << "Failed to select audio source" << std::endl;
                return 1;
            }
        } else {
            std::cerr << "No monitor source found. Please use -s to specify a source." << std::endl;
            return 1;
        }
    }
    
    // Start processing
    std::cout << "Starting audio capture..." << std::endl;
    std::cout << "Press Ctrl+C to stop" << std::endl;
    std::cout << std::endl;
    
    processor->startProcessing();
    
    // Wait for user interrupt
    while (running) {
        sleep(1);
    }
    
    // Cleanup
    processor.reset();
    std::cout << "Program terminated" << std::endl;
    
    return 0;
}
