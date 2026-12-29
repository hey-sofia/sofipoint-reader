add_executable(ReadingPaceTest ReadingPaceTest.cpp)
target_include_directories(ReadingPaceTest PRIVATE ${CMAKE_SOURCE_DIR}/../src)
target_link_libraries(ReadingPaceTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(ReadingPaceTest)
