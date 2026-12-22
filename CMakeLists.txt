cmake_minimum_required(VERSION 3.16)
project(atm_simulator VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

set(ATM_WITH_MYSQL AUTO CACHE STRING "Build the MySQL backend: AUTO, ON or OFF")
option(ATM_BUILD_TESTS "Build unit tests" ON)

# ---------------------------------------------------------------- MySQL lookup
# Finds libmysqlclient via mysql_config (Homebrew's mysql / mysql-client,
# Debian's libmysqlclient-dev). Homebrew installs keg-only, so check its paths.
set(_atm_mysql_found OFF)
if(NOT ATM_WITH_MYSQL STREQUAL "OFF")
  find_program(MYSQL_CONFIG_EXECUTABLE mysql_config
    HINTS /opt/homebrew/opt/mysql-client/bin /opt/homebrew/opt/mysql/bin
          /usr/local/opt/mysql-client/bin /usr/local/opt/mysql/bin)
  if(MYSQL_CONFIG_EXECUTABLE)
    execute_process(COMMAND ${MYSQL_CONFIG_EXECUTABLE} --include
      OUTPUT_VARIABLE _mysql_include OUTPUT_STRIP_TRAILING_WHITESPACE)
    execute_process(COMMAND ${MYSQL_CONFIG_EXECUTABLE} --variable=pkglibdir
      OUTPUT_VARIABLE _mysql_libdir OUTPUT_STRIP_TRAILING_WHITESPACE)
    string(REPLACE "-I" "" _mysql_include "${_mysql_include}")
    separate_arguments(_mysql_include)
    # Link the shared library directly: it already records its own
    # dependencies (ssl, zstd, ...), which mysql_config --libs lists without
    # the directories needed to find them on Homebrew.
    find_library(MYSQLCLIENT_LIBRARY NAMES mysqlclient
      HINTS ${_mysql_libdir} ${_mysql_libdir}/.. PATH_SUFFIXES mysql)
  endif()
  if(MYSQL_CONFIG_EXECUTABLE AND MYSQLCLIENT_LIBRARY)
    set(_mysql_libs ${MYSQLCLIENT_LIBRARY})
    set(_atm_mysql_found ON)
    message(STATUS "MySQL client found: ${MYSQLCLIENT_LIBRARY}")
  elseif(ATM_WITH_MYSQL STREQUAL "ON")
    message(FATAL_ERROR "ATM_WITH_MYSQL=ON but mysql_config was not found. "
                        "Install it with `brew install mysql-client` or `apt install libmysqlclient-dev`.")
  else()
    message(STATUS "MySQL client not found: building demo (in-memory) backend only")
  endif()
endif()

# ------------------------------------------------------------- core library
add_library(atm_core
  src/account.cpp
  src/atm.cpp
  src/console_ui.cpp
  src/db_config.cpp
  src/in_memory_database.cpp
  src/money.cpp
  src/pin_hasher.cpp
  src/transaction.cpp
)
target_include_directories(atm_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)

if(MSVC)
  target_compile_options(atm_core PRIVATE /W4)
else()
  target_compile_options(atm_core PRIVATE -Wall -Wextra -Wpedantic)
endif()

if(_atm_mysql_found)
  target_sources(atm_core PRIVATE src/mysql_database.cpp)
  target_include_directories(atm_core PRIVATE ${_mysql_include})
  target_link_libraries(atm_core PUBLIC ${_mysql_libs})
  target_compile_definitions(atm_core PUBLIC ATM_WITH_MYSQL=1)
endif()

# --------------------------------------------------------------- executable
add_executable(atm src/main.cpp)
target_link_libraries(atm PRIVATE atm_core)

# -------------------------------------------------------------------- tests
if(ATM_BUILD_TESTS)
  enable_testing()
  add_subdirectory(tests)
endif()
