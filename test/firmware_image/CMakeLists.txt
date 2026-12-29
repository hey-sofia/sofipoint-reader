add_executable(FirmwareImageTest FirmwareImageTest.cpp)
target_include_directories(FirmwareImageTest PRIVATE ${CMAKE_SOURCE_DIR}/../src)
target_link_libraries(FirmwareImageTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(FirmwareImageTest)
