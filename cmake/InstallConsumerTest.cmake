# Installs VoidForge into a temporary prefix and builds an external consumer
# project against it with find_package(VoidForge CONFIG REQUIRED).
#
# Required variables (passed with -D):
#   VOIDFORGE_SOURCE_DIR  source directory of this project
#   VOIDFORGE_BINARY_DIR  build directory that holds the configured project
#   VOIDFORGE_WORK_DIR    scratch directory for the prefix and the consumer build
# Optional:
#   VOIDFORGE_CONFIG      configuration name for multi-config generators
#   VOIDFORGE_CXX_FLAGS   compiler flags to pass to the consumer (for example sanitizers)
#   VOIDFORGE_LINKER_FLAGS  linker flags to pass to the consumer

if(NOT VOIDFORGE_SOURCE_DIR OR NOT VOIDFORGE_BINARY_DIR OR NOT VOIDFORGE_WORK_DIR)
  message(FATAL_ERROR "InstallConsumerTest.cmake: missing required variables")
endif()

set(prefix "${VOIDFORGE_WORK_DIR}/prefix")
set(consumerBuild "${VOIDFORGE_WORK_DIR}/consumer-build")
file(REMOVE_RECURSE "${VOIDFORGE_WORK_DIR}")
file(MAKE_DIRECTORY "${VOIDFORGE_WORK_DIR}")

set(installArgs --install "${VOIDFORGE_BINARY_DIR}" --prefix "${prefix}")
if(VOIDFORGE_CONFIG)
  list(APPEND installArgs --config "${VOIDFORGE_CONFIG}")
endif()
execute_process(COMMAND ${CMAKE_COMMAND} ${installArgs} RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err)
if(NOT rc EQUAL 0)
  message(FATAL_ERROR "install failed:\n${out}\n${err}")
endif()

execute_process(
  COMMAND ${CMAKE_COMMAND} -S "${VOIDFORGE_SOURCE_DIR}/tests/consumer" -B "${consumerBuild}"
          -DCMAKE_PREFIX_PATH=${prefix}
          "-DCMAKE_CXX_FLAGS=${VOIDFORGE_CXX_FLAGS}"
          "-DCMAKE_EXE_LINKER_FLAGS=${VOIDFORGE_LINKER_FLAGS}"
  RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err)
if(NOT rc EQUAL 0)
  message(FATAL_ERROR "consumer configure failed:\n${out}\n${err}")
endif()

set(buildArgs --build "${consumerBuild}")
if(VOIDFORGE_CONFIG)
  list(APPEND buildArgs --config "${VOIDFORGE_CONFIG}")
endif()
execute_process(COMMAND ${CMAKE_COMMAND} ${buildArgs} RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err)
if(NOT rc EQUAL 0)
  message(FATAL_ERROR "consumer build failed:\n${out}\n${err}")
endif()
message(STATUS "install-consumer: OK")
