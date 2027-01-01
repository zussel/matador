# Download Catch2 v3 via CPM
CPMAddPackage(
        NAME Catch2
        GITHUB_REPOSITORY catchorg/Catch2
        VERSION 3.16.0
)

list(APPEND CMAKE_MODULE_PATH ${catch2_SOURCE_DIR}/extras)

add_executable(MatadorTests
    query/BinarySerializerTest.cpp
    query/ColumnExpressionTest.cpp
    query/ColumnTest.cpp
    query/CollectionProxyTest.cpp
    query/ConnectionTest.cpp
    query/CriteriaTests.cpp
    query/DeleteIntermediateTest.cpp
    query/DeleteQueryBuilderTest.cpp
    query/DropIntermediateTest.cpp
    query/FieldTest.cpp
    query/IdentifierTest.cpp
    query/InsertIntermediateTest.cpp
    query/InsertQueryBuilderTest.cpp
    query/MetaTableMacroTest.cpp
    query/ObjectProxyTest.cpp
    query/QueryBuilderTest.cpp
    query/QueryResultImplTest.cpp
    query/RelationCompleterTest.cpp
    query/SchemaTest.cpp
    query/SelectIntermediateTest.cpp
    query/SelectQueryBuilderTest.cpp
    query/SessionEnlistmentTest.cpp
    query/StatementCacheTest.cpp
    query/ConnectionStatementCacheTest.cpp
    query/TableTest.cpp
    query/TransactionTest.cpp
    query/UpdateIntermediateTest.cpp
    query/backend/test_backend_service.cpp
    query/backend/test_backend_service.hpp
    query/backend/test_connection.cpp
    query/backend/test_connection.hpp
    query/backend/test_parameter_binder.cpp
    query/backend/test_parameter_binder.hpp
    query/backend/test_result_reader.cpp
    query/backend/test_result_reader.hpp
    query/backend/test_statement.cpp
    query/backend/test_statement.hpp
    query/fixtures/QueryFixture.cpp
    query/fixtures/QueryFixture.hpp
    query/fixtures/SessionFixture.cpp
    query/fixtures/SessionFixture.hpp
    query/utils/RecordingObserver.cpp
    query/utils/RecordingObserver.hpp
    utils/ByteBufferTest.cpp
    utils/ConvertTest.cpp
    utils/DataTypeTest.cpp
    utils/DateTest.cpp
    utils/DependencyInjectionTest.cpp
    utils/MessageBusTest.cpp
    utils/ResultTest.cpp
    utils/StringTest.cpp
    utils/VersionTest.cpp
  query/SnapshotServiceTest.cpp
)

target_include_directories(MatadorTests
    PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_BINARY_DIR}>/../src
)

set_target_properties(MatadorTests PROPERTIES
        CMAKE_CXX_CLANG_TIDY "${CLANG_TIDY_EXE}")

target_link_libraries(MatadorTests PRIVATE matador Catch2::Catch2WithMain)

if(ENABLE_CODE_COVERAGE)
    setup_target_for_coverage_gcovr_xml(
            NAME coverage
            EXECUTABLE unit_tests
            DEPENDENCIES unit_tests
    )
endif()

add_subdirectory(benchmark)

if(MATADOR_BUILD_POSTGRESQL)
    add_subdirectory(backends/postgres)
endif()
