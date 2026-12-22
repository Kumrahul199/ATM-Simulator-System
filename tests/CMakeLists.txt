# doctest is a single header; fetch a pinned release and verify its checksum.
set(DOCTEST_VERSION 2.4.11)
set(DOCTEST_HEADER ${CMAKE_CURRENT_BINARY_DIR}/third_party/doctest/doctest.h)
if(NOT EXISTS ${DOCTEST_HEADER})
  file(DOWNLOAD
    https://raw.githubusercontent.com/doctest/doctest/v${DOCTEST_VERSION}/doctest/doctest.h
    ${DOCTEST_HEADER}
    EXPECTED_HASH SHA256=44faa038e9c3f9728efbda143748d01124ea0a27f4bf78f35a15d8fab2e039fb
    TLS_VERIFY ON
    STATUS _doctest_status)
  list(GET _doctest_status 0 _doctest_code)
  if(NOT _doctest_code EQUAL 0)
    message(FATAL_ERROR "Failed to download doctest: ${_doctest_status}")
  endif()
endif()

add_library(doctest_main STATIC doctest_main.cpp)
target_include_directories(doctest_main PUBLIC ${CMAKE_CURRENT_BINARY_DIR}/third_party)

add_executable(atm_tests
  test_pin_hasher.cpp
  test_money_and_models.cpp
  test_in_memory_database.cpp
  test_atm.cpp
  test_console_ui.cpp
  test_db_config.cpp
)
target_link_libraries(atm_tests PRIVATE atm_core doctest_main)
add_test(NAME atm_tests COMMAND atm_tests)

# Integration tests against a real MySQL server. They are skipped at runtime
# unless ATM_DB_USER is set (see README / GitHub Actions workflow).
if(_atm_mysql_found)
  add_executable(atm_mysql_tests test_mysql_database.cpp)
  target_include_directories(atm_mysql_tests PRIVATE ${_mysql_include})
  target_link_libraries(atm_mysql_tests PRIVATE atm_core doctest_main)
  add_test(NAME atm_mysql_tests COMMAND atm_mysql_tests)
endif()
