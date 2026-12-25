add_library(doctest INTERFACE)
target_include_directories(doctest SYSTEM INTERFACE ${PROJECT_SOURCE_DIR}/third_party/doctest)

add_executable(core_tests main.cpp ecs_tests.cpp math_tests.cpp)
target_link_libraries(core_tests PRIVATE arena_options doctest ecs math)
add_test(NAME core COMMAND core_tests)

add_executable(sim_tests main.cpp sim_tests.cpp)
target_link_libraries(sim_tests PRIVATE arena_options doctest sim)
add_test(NAME sim COMMAND sim_tests)

add_executable(net_tests main.cpp kill_cam_tests.cpp net_tests.cpp predictor_tests.cpp snapshot_buffer_tests.cpp)
target_link_libraries(net_tests PRIVATE arena_options doctest client_core)
add_test(NAME net COMMAND net_tests)

# A real server and real clients over loopback TCP.
add_executable(server_tests main.cpp server_tests.cpp)
target_link_libraries(server_tests PRIVATE arena_options doctest server_core bot_core host_core)
add_test(NAME server COMMAND server_tests)

add_executable(audio_tests main.cpp audio_tests.cpp)
target_link_libraries(audio_tests PRIVATE arena_options doctest sound_bank sim)
add_test(NAME audio COMMAND audio_tests)

# Needs a GPU driver. Uses a hidden window.
add_executable(render_tests main.cpp render_tests.cpp)
target_link_libraries(render_tests PRIVATE arena_options doctest game_view glad)
add_test(NAME render COMMAND render_tests)
