add_library(howl_audio_engine STATIC
    src/engine.cpp
    src/engine_smoke.cpp
    src/wav_decoder.cpp
    src/flac_decoder.cpp
    src/mediacodec_decoder.cpp
    src/decoder_factory.cpp
    src/pcm_ring_buffer.cpp
    src/decode_worker.cpp
    src/gapless_handoff.cpp
    src/queue_controller.cpp
)

target_include_directories(howl_audio_engine
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/../third_party/dr_libs
)

target_compile_features(howl_audio_engine PUBLIC cxx_std_20)

# DecodeWorker uses std::thread.
find_package(Threads REQUIRED)
target_link_libraries(howl_audio_engine PUBLIC Threads::Threads howl_audio_juce)

if(ANDROID)
    # engine.h includes audio_output.h on Android.
    target_include_directories(howl_audio_engine
        PRIVATE
            ${CMAKE_CURRENT_SOURCE_DIR}/../audio-android/include
    )
    # Tier B MPEG audio via NDK MediaExtractor + MediaCodec.
    find_library(mediandk-lib mediandk)
    find_library(android-log-lib log)
    if(mediandk-lib)
        target_link_libraries(howl_audio_engine PUBLIC ${mediandk-lib})
    endif()
    if(android-log-lib)
        target_link_libraries(howl_audio_engine PUBLIC ${android-log-lib})
    endif()
endif()
