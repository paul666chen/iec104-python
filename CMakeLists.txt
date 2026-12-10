cmake_minimum_required(VERSION 3.15)
project(c104 LANGUAGES CXX)

# ##############################################################################
# COMPILE FLAGS
# ##############################################################################

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_VERBOSE_MAKEFILE ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

# ##############################################################################
# GLIBC PTHREAD COMPAT SHIM
# ##############################################################################
# GCC 10+ 的 libstdc++ 在 <mutex>/<condition_variable> 中直接调用
# pthread_mutex_clocklock / pthread_cond_clockwait，这两个符号是 glibc 2.30
# 才引入的。在更旧的发行版（如 Debian buster / glibc 2.28）上编译会报
# "was not declared in this scope"。
#
# 这里检测 glibc 版本，低于 2.30 时把等价实现（基于 pthread_mutex_timedlock /
# pthread_cond_timedwait）编译进模块，并对所有 C++ 源文件 --include 声明头，
# 使上游代码无需任何修改即可在新旧工具链上构建。
#
# 注意：只在类 Unix 平台做检测。Windows 的 MSVC 没有 <pthread.h>，若不排除，
# check_cxx_source_compiles 会因找不到头文件而失败，被误判成「glibc 太旧」，
# 进而在 Windows 上错误启用 shim 导致编译直接崩掉。
set(C104_GLIBC_SHIM_SOURCE "")
set(C104_GLIBC_SHIM_INCLUDE "")
if(UNIX)
    include(CheckCXXSourceCompiles)
    set(CMAKE_REQUIRED_LIBRARIES pthread)
    check_cxx_source_compiles("
      #include <pthread.h>
      #include <time.h>
      int main(void) {
        pthread_cond_t c = PTHREAD_COND_INITIALIZER;
        pthread_mutex_t m = PTHREAD_MUTEX_INITIALIZER;
        struct timespec t = {0, 0};
        pthread_cond_clockwait(&c, &m, CLOCK_MONOTONIC, &t);
        pthread_mutex_clocklock(&m, CLOCK_MONOTONIC, &t);
        return 0;
      }" C104_HAVE_GLIBC_PTHREAD_CLOCK)
    unset(CMAKE_REQUIRED_LIBRARIES)

    if(C104_HAVE_GLIBC_PTHREAD_CLOCK)
        message(STATUS "glibc provides pthread_clock* (>= 2.30): no shim needed")
    else()
        message(STATUS "glibc lacks pthread_clock* (< 2.30): enabling pthread compat shim")
        set(C104_GLIBC_SHIM_SOURCE "${CMAKE_CURRENT_SOURCE_DIR}/src/module/glibc_pthread_shim.cpp")
        set(C104_GLIBC_SHIM_INCLUDE "${CMAKE_CURRENT_SOURCE_DIR}/src/module/glibc_pthread_shim.h")
    endif()
else()
    message(STATUS "non-Unix platform: pthread compat shim not applicable")
endif()

# enable link time optimization
if (MINGW)
    set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -O1 -g0 -fno-lto")
    set(CMAKE_EXE_LINKER_FLAGS "${CMAKE_EXE_LINKER_FLAGS} -fno-lto")
endif()

message(STATUS "Processor: ${CMAKE_SYSTEM_PROCESSOR}")
message(STATUS "ModulePath: ${CMAKE_MODULE_PATH}")

if(DEFINED ENV{TOOLCHAIN})
  message(STATUS "TOOLCHAIN: $ENV{TOOLCHAIN}")
endif()

list(APPEND c104_PRIVATE_DEFINITIONS VERSION_INFO=\"${C104_VERSION_INFO}\")

# ##############################################################################
# pybind11 and Python3
# ##############################################################################

message(STATUS "Add Pybind11")
set(Python_FIND_STRATEGY "LOCATION")
set(Python_FIND_REGISTRY "LAST")
set(PYBIND11_FINDPYTHON ON)
add_subdirectory(depends/pybind11)
list(APPEND c104_tests_PRIVATE_LIBRARIES pybind11::embed)
if(WIN32)
  list(APPEND c104_tests_PRIVATE_LIBRARIES pybind11::windows_extras)
endif()

# Run Python to check for GIL status
execute_process(
  COMMAND
    ${Python_EXECUTABLE} -c
    "import sysconfig; print(bool(sysconfig.get_config_var('Py_GIL_DISABLED')) and 1 or 0)"
  OUTPUT_VARIABLE PYTHON_FREE_THREADED
  OUTPUT_STRIP_TRAILING_WHITESPACE)
if(PYTHON_FREE_THREADED)
  # set Py_GIL_DISABLED=1 to build pybind11 for free threaded python
  list(APPEND c104_PRIVATE_DEFINITIONS Py_GIL_DISABLED=1)
  message(STATUS "Python is running without GIL (free threaded)")

  # fix library path on windows
  if(WIN32 AND DEFINED Python_LIBRARY)
    get_filename_component(_PYTHON_LIB_DIR "${Python_LIBRARY}" DIRECTORY)
    get_filename_component(_PYTHON_LIB_NAME "${Python_LIBRARY}" NAME_WE)
    get_filename_component(_PYTHON_LIB_EXT "${Python_LIBRARY}" EXT)

    # Check if library name already has 't' suffix
    if(NOT _PYTHON_LIB_NAME MATCHES "t$")
      set(_PYTHON_LIB_NAME "${_PYTHON_LIB_NAME}t")
      set(_CORRECTED_PYTHON_LIBRARY
          "${_PYTHON_LIB_DIR}/${_PYTHON_LIB_NAME}${_PYTHON_LIB_EXT}")

      message(STATUS "Hotfix free-threaded Python library path:")
      message(STATUS "  Original: ${Python_LIBRARY}")
      message(STATUS "  Corrected: ${_CORRECTED_PYTHON_LIBRARY}")

      # Verify the corrected library exists
      if(EXISTS "${_CORRECTED_PYTHON_LIBRARY}")
        set(Python_LIBRARY
            "${_CORRECTED_PYTHON_LIBRARY}"
            CACHE STRING "Path to Python library" FORCE)
        set(Python_LIBRARIES
            "${_CORRECTED_PYTHON_LIBRARY}"
            CACHE STRING "Python libraries" FORCE)
      else()
        message(
          WARNING
            "Corrected Python library file not found: ${_CORRECTED_PYTHON_LIBRARY}"
        )
      endif()
    endif()

  endif()
else()
  message(STATUS "Python is running with GIL (classic)")
endif()

# ##############################################################################
# atomic
# ##############################################################################

set(ATOMIC_TEST_SOURCE
    "
        #include <atomic>
        int main() { std::atomic<int64_t> i(0); i++; return 0; }
    ")
check_cxx_source_compiles("${ATOMIC_TEST_SOURCE}" ATOMIC_INT64_IS_BUILTIN)
if(NOT ATOMIC_INT64_IS_BUILTIN)
  set(CMAKE_REQUIRED_LIBRARIES atomic)
  check_cxx_source_compiles("${ATOMIC_TEST_SOURCE}"
                            ATOMIC_INT64_REQUIRES_LIBATOMIC)
  if(ATOMIC_INT64_REQUIRES_LIBATOMIC)
    list(APPEND c104_PRIVATE_LIBRARIES atomic)
    list(APPEND c104_tests_PRIVATE_LIBRARIES atomic)
  endif()
  unset(CMAKE_REQUIRED_LIBRARIES)
endif()

# ##############################################################################
# lib60870-C 2.3.3
# ##############################################################################
message(STATUS "Add lib60870")
set(BUILD_COMMON
    ON
    CACHE BOOL "Build the platform abstraction layer (HAL)")
set(BUILD_HAL
    ON
    CACHE BOOL
          "Build common code (shared with other libraries - e.g. libiec61850)")
set(BUILD_EXAMPLES
    OFF
    CACHE BOOL "Build the examples")
set(BUILD_TESTS
    OFF
    CACHE BOOL "Build the tests")
if(EXISTS "${PROJECT_SOURCE_DIR}/depends/mbedtls/library")
  message(STATUS "> copy mbedtls")
  file(
    MAKE_DIRECTORY
    "${PROJECT_SOURCE_DIR}/depends/lib60870/lib60870-C/dependencies/mbedtls-3.6"
  )
  file(
    COPY depends/mbedtls/library depends/mbedtls/include
         depends/mbedtls/CMakeLists.txt
    DESTINATION
      "${PROJECT_SOURCE_DIR}/depends/lib60870/lib60870-C/dependencies/mbedtls-3.6"
  )
else()
  if(EXISTS
     "${PROJECT_SOURCE_DIR}/depends/lib60870/lib60870-C/dependencies/mbedtls-3.6/library"
  )
    message(STATUS " > Use existing copy of mbedtls")
  else()
    message(FATAL_ERROR "> mbedtls not found")
  endif()
endif()
add_subdirectory(depends/lib60870/lib60870-C)
list(APPEND c104_PRIVATE_LIBRARIES lib60870)
list(APPEND c104_tests_PRIVATE_LIBRARIES lib60870)

# ##############################################################################
# c104
# ##############################################################################

include_directories(
  src depends/lib60870/lib60870-C/src/inc/api
  depends/lib60870/lib60870-C/src/hal/inc
  depends/lib60870/lib60870-C/src/common/inc depends/mbedtls/include)

set(c104_SOURCES
    src/numbers.h
    src/enums.h
    src/enums.cpp
    src/types.cpp
    src/types.h
    src/ProtocolParameters.cpp
    src/ProtocolParameters.h
    src/module/Callback.h
    src/module/ScopedGilAcquire.h
    src/module/ScopedGilRelease.h
    src/module/ThreadOwner.h
    src/module/TaskLimiter.h
    src/module/GilAwareMutex.h
    src/module/GilState.h
    src/object/DateTime.cpp
    src/object/DateTime.h
    src/object/Information.h
    src/object/DataPoint.h
    src/object/Station.h
    src/remote/Helper.h
    src/remote/Helper.cpp
    src/remote/TransportSecurity.cpp
    src/remote/TransportSecurity.h
    src/remote/Connection.cpp
    src/remote/Connection.h
    src/remote/message/IMessageInterface.h
    src/remote/message/IncomingMessage.cpp
    src/remote/message/IncomingMessage.h
    src/remote/message/OutgoingMessage.cpp
    src/remote/message/OutgoingMessage.h
    src/remote/message/PointCommand.cpp
    src/remote/message/PointCommand.h
    src/remote/message/PointMessage.cpp
    src/remote/message/PointMessage.h
    src/remote/message/Batch.cpp
    src/remote/message/Batch.h
    src/Client.cpp
    src/Client.h
    src/ServerConnection.cpp
    src/ServerConnection.h
    src/Server.cpp
    src/Server.h
    src/object/Information.cpp
    src/object/DataPoint.cpp
    src/object/Station.cpp
    src/python.cpp)

pybind11_add_module(_c104 MODULE OPT_SIZE ${c104_SOURCES} ${C104_GLIBC_SHIM_SOURCE})

if(c104_PRIVATE_LIBRARIES)
  target_link_libraries(_c104 PRIVATE ${c104_PRIVATE_LIBRARIES})
endif()

target_compile_definitions(_c104 PRIVATE ${c104_PRIVATE_DEFINITIONS})

# 旧 glibc 上强制包含 shim 声明头，让 libstdc++ 的 <mutex>/<condition_variable>
# 能看到 pthread_mutex_clocklock / pthread_cond_clockwait 的声明。
if(C104_GLIBC_SHIM_INCLUDE)
  target_compile_options(_c104 PRIVATE -include ${C104_GLIBC_SHIM_INCLUDE})
endif()

# ##############################################################################
# LIBSTDC++ SYMBOL ISOLATION
# ##############################################################################
# 背景：若本模块把 libstdc++ 静态链接进 .so，而同进程内的其它 C++ 扩展
# （例如 pyiec61850）动态链接 libstdc++，两者会各自持有一份 std::type_info
# 与异常处理运行时，跨模块的 dynamic_cast / 异常匹配失败，表现为 pybind11
# 抛莫名的 std::bad_cast。
#
# 在缺少足够新 libstdc++.so 的旧发行版上无法改成动态链接，因此改用链接器
# 的符号版本脚本：本模块只导出 PyInit__c104，其余所有符号（含静态 libstdc++
# 的全部符号）设为 local，避免污染进程全局符号表。
if(UNIX AND NOT APPLE AND EXISTS "${PROJECT_SOURCE_DIR}/cmake/c104_exports.map")
  target_link_options(
    _c104 PRIVATE
    "LINKER:--version-script=${PROJECT_SOURCE_DIR}/cmake/c104_exports.map"
    "LINKER:--exclude-libs,ALL")
endif()

# ##############################################################################
# Tests with Catch2
# ##############################################################################

# if(EXISTS "${PROJECT_SOURCE_DIR}/depends/catch/src"
#    AND EXISTS "${PROJECT_SOURCE_DIR}/tests/main.cpp")
#   message(STATUS "Add catch2 and tests")

#  add_executable(
#    c104_tests
#    ${c104_SOURCES}
#    tests/test_object_datapoint.cpp
#    tests/test_object_station.cpp
#    tests/test_remote_message_batch.cpp
#    tests/test_remote_message_helper.cpp
#    tests/test_server_interrogation.cpp
#    tests/test_enums_types.cpp
#    tests/test_message.cpp
#    tests/test_transport_security.cpp
#    tests/test_object.cpp
#    tests/test_server.cpp
#    tests/test_connection_client.cpp
#    tests/test_loopback.cpp
#    tests/test_protocol_parameters.cpp
#    tests/test_module_functions.cpp
#    tests/test_callback_signature.cpp
#    tests/test_point_logic.cpp
#    tests/test_enum_sweep.cpp
#    tests/test_teardown.cpp
#    tests/test_security_low.cpp
#    tests/test_gil_state.cpp
#    tests/main.cpp)

#   if(TARGET c104_tests)
#     set(CMAKE_INTERPROCEDURAL_OPTIMIZATION OFF)

#     add_subdirectory(depends/catch)
#     list(APPEND c104_tests_PRIVATE_LIBRARIES Catch2::Catch2)

#     if(c104_tests_PRIVATE_LIBRARIES)
#       target_link_libraries(c104_tests PRIVATE ${c104_tests_PRIVATE_LIBRARIES})
#     endif()

#     include(CTest)
#     include(Catch)
#     catch_discover_tests(c104_tests)

#   endif()

#   add_executable(c104_test_client ${c104_SOURCES} src/main_client.cpp)

#   if(c104_tests_PRIVATE_LIBRARIES)
#     target_link_libraries(c104_test_client
#                           PRIVATE ${c104_tests_PRIVATE_LIBRARIES})
#   endif()

#   add_executable(c104_test_server ${c104_SOURCES} src/main_server.cpp)

#   if(c104_tests_PRIVATE_LIBRARIES)
#     target_link_libraries(c104_test_server
#                           PRIVATE ${c104_tests_PRIVATE_LIBRARIES})
#   endif()
# else()
#   message(STATUS "Skip catch2 and tests")
# endif()
