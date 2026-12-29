add_executable(BookExitTest BookExitTest.cpp)
target_include_directories(BookExitTest PRIVATE ${CMAKE_SOURCE_DIR}/../src/activities/reader)
target_link_libraries(BookExitTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(BookExitTest)
