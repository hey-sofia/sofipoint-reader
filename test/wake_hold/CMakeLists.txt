add_executable(WakeHoldTest WakeHoldTest.cpp)
target_include_directories(WakeHoldTest PRIVATE ${CMAKE_SOURCE_DIR}/../lib/hal)
target_link_libraries(WakeHoldTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(WakeHoldTest)
