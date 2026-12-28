add_executable(ReadingFactsTest ReadingFactsTest.cpp ${CMAKE_SOURCE_DIR}/../src/util/ReadingFacts.cpp)
target_include_directories(ReadingFactsTest PRIVATE ${CMAKE_SOURCE_DIR}/../src)
target_link_libraries(ReadingFactsTest PRIVATE crosspoint_test_common GTest::gtest_main)
gtest_discover_tests(ReadingFactsTest)
