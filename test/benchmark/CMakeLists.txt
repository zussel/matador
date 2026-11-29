list(APPEND CMAKE_MODULE_PATH ${catch2_SOURCE_DIR}/extras)

add_executable(Benchmarks
  query/StatementCacheBenchmark.cpp
  ../query/backend/test_backend_service.cpp
  ../query/backend/test_backend_service.hpp
  ../query/backend/test_connection.cpp
  ../query/backend/test_connection.hpp
  ../query/backend/test_parameter_binder.cpp
  ../query/backend/test_parameter_binder.hpp
  ../query/backend/test_result_reader.cpp
  ../query/backend/test_result_reader.hpp
  ../query/backend/test_statement.cpp
  ../query/backend/test_statement.hpp
  ../utils/MetricsObserver.hpp
  ../utils/MetricsObserver.cpp
  ../utils/RecordingObserver.hpp
  ../utils/RecordingObserver.cpp
)

target_link_libraries(Benchmarks matador Catch2::Catch2WithMain)

target_include_directories(Benchmarks
  PUBLIC
  PRIVATE $<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}>/test
  $<BUILD_INTERFACE:${CMAKE_CURRENT_BINARY_DIR}>/../../src
)

#if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
#  target_compile_options(CoreTests PRIVATE -coverage)
#  target_link_options(CoreTests PRIVATE -coverage)
#endif ()

add_test(NAME Benchmarks COMMAND Benchmarks)
