add_library(doctest INTERFACE)
target_include_directories(doctest SYSTEM INTERFACE ${PROJECT_SOURCE_DIR}/third_party/doctest)

add_executable(sim_tests sim_tests.cpp)
target_link_libraries(sim_tests PRIVATE arena_options doctest sim)
add_test(NAME sim COMMAND sim_tests)

# Needs a GPU driver. Uses a hidden window.
add_executable(render_tests render_tests.cpp)
target_link_libraries(render_tests PRIVATE arena_options doctest render glad)
add_test(NAME render COMMAND render_tests)
