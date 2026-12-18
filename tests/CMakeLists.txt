find_package(doctest REQUIRED)

add_executable(lang_tests test_main.cpp test_vector.cpp)
target_link_libraries(lang_tests PRIVATE langcore doctest::doctest)

include(doctest)
doctest_discover_tests(lang_tests)