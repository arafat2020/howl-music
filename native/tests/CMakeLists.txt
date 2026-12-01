# Host-only GoogleTest suite. Never linked into the Android .so.

include(FetchContent)
include(GoogleTest)

# Pin tag — avoid floating main. Requires network on first configure.
FetchContent_Declare(
    googletest
    GIT_REPOSITORY https://github.com/google/googletest.git
    GIT_TAG        v1.15.2
    GIT_SHALLOW    TRUE
)

set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(googletest)

add_executable(howl_native_tests
    test_engine_lifecycle.cpp
    test_sine_osc.cpp
    test_wav_decoder.cpp
    test_pcm_ring_buffer.cpp
    test_queue_controller.cpp
    test_flac_decoder.cpp
    test_process_graph.cpp
    test_graphic_eq.cpp
    test_eq_state.cpp
    test_eq_diagnosis.cpp
    test_eq_headroom_level.cpp
    test_eq_repair.cpp
    test_analysis_snapshot.cpp
    test_gapless_handoff.cpp
)

target_link_libraries(howl_native_tests
    PRIVATE
        howl_audio_engine
        howl_audio_juce
        GTest::gtest_main
)

target_compile_features(howl_native_tests PRIVATE cxx_std_20)

target_compile_definitions(howl_native_tests
    PRIVATE
        HOWL_FIXTURES_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures"
        HOWL_OBOE_OUTPUT="${CMAKE_CURRENT_SOURCE_DIR}/../audio-android/src/oboe_output.cpp"
)

gtest_discover_tests(howl_native_tests
    DISCOVERY_MODE PRE_TEST
)
