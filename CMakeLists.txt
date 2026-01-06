cmake_minimum_required(VERSION 3.16)
project(AudioSummarizer)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Find required packages
find_package(PkgConfig REQUIRED)
pkg_check_modules(PULSEAUDIO REQUIRED libpulse)

# Find Boost - simplified approach for Arch Linux
find_package(Boost 1.65 REQUIRED)

# Include directories
include_directories(${PULSEAUDIO_INCLUDE_DIRS})
include_directories(cpp/include)

# Add executable for single audio capture
add_executable(audio_capture 
    cpp/src/main.cpp
    cpp/src/audio_capture.cpp
    cpp/src/shared_memory_manager.cpp
    cpp/src/audio_processor.cpp
)

# Add executable for duplex audio capture
add_executable(duplex_audio_capture
    cpp/src/duplex_main.cpp
    cpp/src/duplex_audio_capture.cpp
    cpp/src/audio_capture.cpp
    cpp/src/audio_mixer.cpp
)

# Add executable for audio mixer example
add_executable(audio_mixer_example
    cpp/src/mixer_example.cpp
    cpp/src/audio_capture.cpp
    cpp/src/audio_mixer.cpp
    cpp/src/duplex_audio_capture.cpp
)

# Link libraries for audio_capture
target_link_libraries(audio_capture 
    ${PULSEAUDIO_LIBRARIES}
    pulse-simple
    pthread
)

# Link libraries for duplex_audio_capture
target_link_libraries(duplex_audio_capture 
    ${PULSEAUDIO_LIBRARIES}
    pulse-simple
    pthread
)

# Link libraries for audio_mixer_example
target_link_libraries(audio_mixer_example
    ${PULSEAUDIO_LIBRARIES}
    pulse-simple
    pthread
)

# Link Boost filesystem library
target_link_libraries(audio_capture boost_filesystem)
target_link_libraries(duplex_audio_capture boost_filesystem)
target_link_libraries(audio_mixer_example boost_filesystem)

# Compiler flags
target_compile_options(audio_capture PRIVATE ${PULSEAUDIO_CFLAGS_OTHER})
target_compile_options(duplex_audio_capture PRIVATE ${PULSEAUDIO_CFLAGS_OTHER})
target_compile_options(audio_mixer_example PRIVATE ${PULSEAUDIO_CFLAGS_OTHER})

# Install targets
install(TARGETS audio_capture duplex_audio_capture audio_mixer_example DESTINATION bin)