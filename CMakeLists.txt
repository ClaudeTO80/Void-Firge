cmake_minimum_required(VERSION 3.20)
project(VoidForge VERSION 0.1.0 LANGUAGES CXX)

option(VOIDFORGE_BUILD_TESTS "Build Void Forge tests" ON)
option(VOIDFORGE_BUILD_EXAMPLES "Build examples" ON)

add_library(voidforge-data-contract src/validation.cpp src/evaluator.cpp)
add_library(voidforge-optimization src/optimization/optimizer.cpp)
add_library(VoidForge::optimization ALIAS voidforge-optimization)
target_compile_features(voidforge-optimization PUBLIC cxx_std_17)
target_include_directories(voidforge-optimization PUBLIC
  $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
  $<INSTALL_INTERFACE:include>)
target_link_libraries(voidforge-optimization PUBLIC VoidForge::data-contract)
set_target_properties(voidforge-optimization PROPERTIES CXX_EXTENSIONS OFF POSITION_INDEPENDENT_CODE ON EXPORT_NAME optimization)
add_library(VoidForge::data-contract ALIAS voidforge-data-contract)
add_library(SIMP::data-contract ALIAS voidforge-data-contract)
target_compile_features(voidforge-data-contract PUBLIC cxx_std_17)
target_include_directories(voidforge-data-contract PUBLIC
  $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
  $<INSTALL_INTERFACE:include>)
set_target_properties(voidforge-data-contract PROPERTIES
  CXX_EXTENSIONS OFF POSITION_INDEPENDENT_CODE ON EXPORT_NAME data-contract)

# Optional transport/serialization layer. It has no third-party dependencies and
# is kept separate so applications can omit JSON support entirely.
add_library(voidforge-json src/json_codec.cpp src/json_exchange.cpp)
add_library(VoidForge::json ALIAS voidforge-json)
target_compile_features(voidforge-json PUBLIC cxx_std_17)
target_include_directories(voidforge-json PUBLIC
  $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
  $<INSTALL_INTERFACE:include>)
target_link_libraries(voidforge-json PUBLIC VoidForge::data-contract)
set_target_properties(voidforge-json PROPERTIES
  CXX_EXTENSIONS OFF POSITION_INDEPENDENT_CODE ON EXPORT_NAME json)

foreach(target voidforge-data-contract voidforge-json voidforge-optimization)
  if(MSVC)
    target_compile_options(${target} PRIVATE /W4 /permissive- /Zc:__cplusplus)
  else()
    target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic)
  endif()
endforeach()

if(VOIDFORGE_BUILD_EXAMPLES)
  add_executable(voidforge-contract-example examples/minimal.cpp)
  target_link_libraries(voidforge-contract-example PRIVATE VoidForge::data-contract)
  add_executable(voidforge-end-to-end examples/end_to_end.cpp)
  target_link_libraries(voidforge-end-to-end PRIVATE VoidForge::optimization)
endif()

if(VOIDFORGE_BUILD_TESTS)
  enable_testing()
  add_executable(voidforge-contract-tests tests/test_contract.cpp)
  target_link_libraries(voidforge-contract-tests PRIVATE VoidForge::data-contract)
  add_test(NAME voidforge-contract-tests COMMAND voidforge-contract-tests)

  add_executable(voidforge-json-tests tests/test_json.cpp)
  target_link_libraries(voidforge-json-tests PRIVATE VoidForge::json)
  add_test(NAME voidforge-json-tests COMMAND voidforge-json-tests)

  add_executable(voidforge-optimization-tests tests/test_optimization.cpp)
  target_link_libraries(voidforge-optimization-tests PRIVATE VoidForge::optimization)
  add_test(NAME voidforge-optimization-tests COMMAND voidforge-optimization-tests)
  if(VOIDFORGE_BUILD_EXAMPLES)
    add_test(NAME voidforge-end-to-end COMMAND voidforge-end-to-end)
  endif()

  add_executable(voidforge-exchange-tests tests/test_exchange.cpp)
  target_link_libraries(voidforge-exchange-tests PRIVATE VoidForge::json)
  add_test(NAME voidforge-exchange-tests COMMAND voidforge-exchange-tests)
  # Keep assert-based test checks active in Release configurations too.
  if(MSVC)
    target_compile_options(voidforge-contract-tests PRIVATE /UNDEBUG)
    target_compile_options(voidforge-json-tests PRIVATE /UNDEBUG)
    target_compile_options(voidforge-exchange-tests PRIVATE /UNDEBUG)
    target_compile_options(voidforge-optimization-tests PRIVATE /UNDEBUG)
  else()
    target_compile_options(voidforge-contract-tests PRIVATE -UNDEBUG)
    target_compile_options(voidforge-json-tests PRIVATE -UNDEBUG)
    target_compile_options(voidforge-exchange-tests PRIVATE -UNDEBUG)
    target_compile_options(voidforge-optimization-tests PRIVATE -UNDEBUG)
  endif()
endif()
include(GNUInstallDirs)
install(TARGETS voidforge-data-contract voidforge-json voidforge-optimization EXPORT VoidForgeTargets
  ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
  LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
  RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(DIRECTORY include/ DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
install(EXPORT VoidForgeTargets NAMESPACE VoidForge:: DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/VoidForge)
include(CMakePackageConfigHelpers)
configure_package_config_file(cmake/VoidForgeConfig.cmake.in
  ${CMAKE_CURRENT_BINARY_DIR}/VoidForgeConfig.cmake
  INSTALL_DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/VoidForge)
write_basic_package_version_file(${CMAKE_CURRENT_BINARY_DIR}/VoidForgeConfigVersion.cmake
  VERSION ${PROJECT_VERSION} COMPATIBILITY SameMajorVersion)
install(FILES
  ${CMAKE_CURRENT_BINARY_DIR}/VoidForgeConfig.cmake
  ${CMAKE_CURRENT_BINARY_DIR}/VoidForgeConfigVersion.cmake
  DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/VoidForge)
