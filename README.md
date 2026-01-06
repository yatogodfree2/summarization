# AI Audio Summarizer

A comprehensive audio capture and processing system for transcription and summarization with local open-source models.

## 🎯 Current Functionality

### Audio Recording System
- **Universal Audio Capture**: Record from any audio device in your system
- **Multiple Formats**: Support for mono16k (speech) and stereo44k (high-quality)
- **Device Management**: Automatic detection and listing of available audio sources
- **Real-time Processing**: Live audio capture with configurable duration
- **System Audio Recording**: Capture output from any application
- **Duplex Capture**: Simultaneous recording of input and output audio sources
- **Audio Mixing**: Intelligent mixing of multiple sources with clipping prevention

### Speech-to-Text & Summarization
- **Local Processing**: Whisper for transcription, Ollama for summarization  
- **Structured Reports**: Automatic generation of meeting summaries with key topics, decisions, and action items
- **Flexible Output**: Support for JSON, TXT, SRT, and Markdown formats
- **YAML Configuration**: Customizable prompts and model settings
- **Organized Storage**: All outputs saved to dedicated directories
- **Unified Pipeline**: Complete audio processing from recording to final report
- **Batch Processing**: Handle multiple audio files automatically

### Key Features
- 🎙️ **Multi-device Support**: 9 different audio sources including Bluetooth, webcams, microphones
- 🎵 **Format Flexibility**: Optimized formats for speech (16kHz mono) and music (44.1kHz stereo)
- ⚡ **Real-time Validation**: Parameter checking with helpful error messages
- 🛠️ **Integrated Tools**: Built-in setup, cleanup, and device listing
- 📊 **Detailed Feedback**: File size, duration, and recording status
- 📁 **Organized Output**: All files saved to `output/<filename>/` directories
- ⚙️ **YAML Configuration**: Customizable prompts via `config/summary_prompt.yaml`

## 🚀 Quick Start

### Prerequisites
```bash
# Build the audio capture application
cd build
make

# Install Python dependencies
cd python
pip install -r requirements.txt

# Setup Ollama (required for summarization)
ollama pull mistral  # or your preferred model
```

### Basic Usage
```bash
# Show available devices
./audio_recorder.sh --list

# Record 10 seconds from Bluetooth device
./audio_recorder.sh -d 8 -t 10 -o bluetooth_test.wav

# Process audio with transcription and summarization
python python/src/audio_processor.py bluetooth_test.wav

# Setup PulseAudio for system audio recording
./audio_recorder.sh --setup

# Cleanup hanging processes
./audio_recorder.sh --cleanup
```

## 🎯 Audio Processing Pipeline

### Complete Audio Processing
```bash
# Process audio with automatic output directory creation
python python/src/audio_processor.py audio_file.wav

# Process with custom output directory
python python/src/audio_processor.py audio_file.wav -o my_meeting_summary

# Process with custom YAML configuration
python python/src/audio_processor.py audio_file.wav --config config/custom_prompt.yaml

# Batch processing multiple files
python python/src/audio_processor.py file1.wav file2.wav --batch
```

## 🎛️ Advanced Audio Features

### Duplex Audio Capture
```bash
# Simultaneous input/output recording with mixing
cd cpp/build
./duplex_audio_capture

# This creates:
# - input_audio.wav (microphone input)
# - output_audio.wav (system audio output)  
# - mixed_stereo.wav (combined stereo output)
```

### Audio Mixing Capabilities
- **Intelligent Mixing**: Combines multiple audio sources without clipping
- **Automatic Resampling**: Handles different sample rates seamlessly
- **Soft Limiting**: Prevents audio distortion with 0.8 max volume
- **Stereo Output**: Creates identical L/R channels for optimal transcription
- **Real-time Statistics**: Monitor clipping events and audio levels

### Individual Components
```bash
# Transcribe audio to Markdown with output directory
python python/src/transcribe_audio.py audio.wav -f md --output-dir transcripts/

# Generate summary from transcript with custom output directory
python python/src/summary_generator.py transcript.md --output-dir reports/

# Use custom prompt configuration
python python/src/summary_generator.py transcript.md --config config/custom_prompt.yaml
```

### Output Structure
```
/home/yatogodfree/Projects/summarization/
├── build/
├── config/
├── cpp/
├── python/
├── output/                    # Создается автоматически
│   ├── meeting_audio/
│   │   ├── meeting_audio.wav          # Исходный аудиофайл
│   │   ├── meeting_audio.md           # Transcription
│   │   └── meeting_audio.report.md    # Structured summary
│   ├── interview_john/
│   │   ├── interview_john.wav
│   │   ├── interview_john.md
│   │   └── interview_john.report.md
│   └── custom_folder/               # С -o custom_folder
│       ├── custom_folder.wav
│       ├── custom_folder.md
│       └── custom_folder.report.md
└── test_results/
```

## 📋 Available Options

| Option | Short | Description |
|--------|-------|-------------|
| `--device` | `-d` | Audio device number (1-9) |
| `--time` | `-t` | Recording duration in seconds (0 = manual) |
| `--output` | `-o` | Output filename |
| `--format` | `-f` | Audio format: `mono16k` or `stereo44k` |
| `--list` | `-l` | Show available devices |
| `--setup` | `-s` | Configure PulseAudio for system audio |
| `--cleanup` | `-c` | Clean up hanging processes |
| `--help` | `-h` | Show help |

## 🎛️ Audio Devices

| ID | Device | Type | Use Case |
|----|--------|------|----------|
| 1 | Noise Canceling source | Filter | Noise reduction |
| 2 | Monitor of Ryzen HD Audio | System | Built-in audio output |
| 3 | Ryzen HD Audio Input | Microphone | Built-in mic |
| 4 | Monitor of HDMI Audio | System | HDMI audio output |
| 5 | C920 PRO HD Webcam | Microphone | Webcam mic |
| 6 | Monitor of Shure MV6 | System | Shure headphone output |
| 7 | Shure MV6 Microphone | Microphone | External mic |
| 8 | Monitor of Sound Blaster GS3 | System | Bluetooth output |
| 9 | MAJOR IV | System | Headphone output |

## 🎵 Audio Formats

### Mono16k (Default)
- **Sample Rate**: 16kHz
- **Channels**: 1 (Mono)
- **Use Case**: Speech recognition, transcription
- **File Size**: Smaller, optimized for voice

### Stereo44k
- **Sample Rate**: 44.1kHz
- **Channels**: 2 (Stereo)
- **Use Case**: Music, high-quality audio
- **File Size**: Larger, full frequency range

## 💡 Usage Examples

### Speech Recording
```bash
# Record speech for transcription
./audio_recorder.sh -d 7 -t 120 -o speech_2min.wav -f mono16k
```

### Music Recording
```bash
# High-quality stereo recording
./audio_recorder.sh -d 8 -t 60 -o music_hq.wav -f stereo44k
```

### System Audio Capture
```bash
# Record system audio output
./audio_recorder.sh -d 2 -t 300 -o system_audio_5min.wav
```

### Manual Recording
```bash
# Manual recording with Ctrl+C to stop
./audio_recorder.sh -d 5 -t 0 -o manual_recording.wav
```

## 🔧 System Setup

### PulseAudio Configuration
```bash
# Configure system audio recording
./audio_recorder.sh --setup

# Then in pavucontrol:
# 1. Go to Recording tab
# 2. Find AudioSummarizer
# 3. Select 'Monitor of Ryzen HD Audio Controller'
```

### Process Management
```bash
# Clean up hanging processes
./audio_recorder.sh --cleanup

# Check if processes are running
pgrep -f audio_capture
```

## 📊 Output Information

After recording, the script provides:
```
✅ Запись завершена успешно!
ℹ️  📁 Файл: recording.wav
ℹ️  📊 Размер: 320K
ℹ️  ⏱️  Длительность: 5 секунд
```

## 🛠️ Troubleshooting

### Common Issues

**"audio_capture not found"**
```bash
cd build && make
```

**No audio recorded**
```bash
# Check device list
./audio_recorder.sh --list

# Try different device
./audio_recorder.sh -d 2 -t 5 -o test.wav
```

**Silence in recording**
```bash
# Setup PulseAudio
./audio_recorder.sh --setup

# Check volume levels
pavucontrol
```

**Whisper transcription fails**
```bash
# Check Python dependencies
pip install -r python/requirements.txt

# Verify Whisper installation
python -c "import pywhispercpp; print('Whisper OK')"
```

**Ollama connection error**
```bash
# Check Ollama status
ollama list

# Start Ollama service
ollama serve

# Pull required model
ollama pull mistral
```

**Memory errors during processing**
```bash
# Use smaller Whisper model
python python/src/audio_processor.py audio.wav --whisper-model tiny

# Reduce batch size for multiple files
python python/src/audio_processor.py *.wav --batch --batch-size 1
```

## 🏗️ Project Structure

```
summarization/
├── build/                 # Compiled C++ application
├── cpp/                   # C++ source code
│   ├── include/          # Header files
│   ├── src/              # Implementation
│   └── README.md         # C++ component documentation
├── python/               # Python ML processing
│   ├── src/              # Processing modules
│   └── requirements.txt  # Python dependencies
├── models/               # ML models directory
├── config/               # Configuration files
│   └── summary_prompt.yaml  # Summarization prompts
├── output/               # Generated transcripts and reports
├── test_results/         # Test recordings and results
├── audio_recorder.sh     # Main recording script
├── ARCHITECTURE.md       # Technical architecture
└── README.md            # This file
```

## 📋 Requirements

### System Requirements
- **OS**: Linux (Arch Linux)

### Software Dependencies
- **C++ Compiler**: GCC 9.0+ or Clang 10.0+
- **CMake**: 3.16+
- **PulseAudio**: For system audio capture
- **ffprobe**: For audio file information
- **Python 3.8+**: For ML processing
- **Ollama**: Local LLM server for summarization
- **pywhispercpp**: Whisper transcription engine
- **PyTorch**: ML framework
- **Transformers**: Hugging Face transformers library

### Audio Hardware
- Any supported audio device (built-in, USB, Bluetooth)
- Optional: External microphones or audio interfaces


**Version**: 2.0  
**Last Updated**: 2025-01-06  
**Status**: Complete audio recording and ML processing pipeline