# framegen on its own: the frame pacer and the Lossless generator, for hosts outside Gamescope.
# Needs the Vulkan headers and SPIRV-Headers (the fork's thirdparty/SPIRV-Headers submodule, or
# FRAMEGEN_SPIRV_HEADERS_DIR pointing at another copy's include/spirv/unified1).
cmake_minimum_required(VERSION 3.20)
project(framegen LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(Vulkan REQUIRED)
set(FRAMEGEN_SPIRV_HEADERS_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../thirdparty/SPIRV-Headers/include/spirv/unified1"
    CACHE PATH "Directory holding spirv.hpp")
if(NOT EXISTS "${FRAMEGEN_SPIRV_HEADERS_DIR}/spirv.hpp")
    message(FATAL_ERROR "framegen needs spirv.hpp in FRAMEGEN_SPIRV_HEADERS_DIR (${FRAMEGEN_SPIRV_HEADERS_DIR})")
endif()

set(FRAMEGEN_DXBC_SPIRV_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../subprojects/dxbc-spirv"
    CACHE PATH "dxbc-spirv's sources, with their SPIR-V headers submodule")
if(NOT EXISTS "${FRAMEGEN_DXBC_SPIRV_DIR}/submodules/spirv_headers/include")
    message(FATAL_ERROR "framegen needs dxbc-spirv and its submodule in FRAMEGEN_DXBC_SPIRV_DIR (${FRAMEGEN_DXBC_SPIRV_DIR})")
endif()
# dxbc-spirv (MIT) translates the Direct3D shaders of a Lossless.dll without SPIR-V ones.
file(GLOB dxbc_spirv_sources CONFIGURE_DEPENDS
    "${FRAMEGEN_DXBC_SPIRV_DIR}/dxbc/*.cpp" "${FRAMEGEN_DXBC_SPIRV_DIR}/ir/*.cpp"
    "${FRAMEGEN_DXBC_SPIRV_DIR}/ir/passes/*.cpp" "${FRAMEGEN_DXBC_SPIRV_DIR}/spirv/*.cpp"
    "${FRAMEGEN_DXBC_SPIRV_DIR}/util/*.cpp")

add_library(framegen STATIC
    ${dxbc_spirv_sources}
    src/ComputeImage.cpp
    src/Device.cpp
    src/DxbcTranslation.cpp
    src/FramePacer.cpp
    src/LosslessGenerator.cpp
    src/LosslessImages.cpp
    src/LosslessPipelines.cpp
    src/LosslessShaders.cpp
    src/PeResources.cpp
    src/SpirvInterface.cpp
)
add_library(framegen::framegen ALIAS framegen)
set_target_properties(framegen PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_include_directories(framegen
    PUBLIC "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>" "$<INSTALL_INTERFACE:include>"
    PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src" "${FRAMEGEN_SPIRV_HEADERS_DIR}" "${FRAMEGEN_DXBC_SPIRV_DIR}")
target_link_libraries(framegen PUBLIC Vulkan::Headers)

option(FRAMEGEN_BUILD_TESTS "Build framegen's tests" OFF)
if(FRAMEGEN_BUILD_TESTS)
    enable_testing()
    add_executable(framegen_pacer_replay tests/FramePacerReplay.cpp)
    target_link_libraries(framegen_pacer_replay PRIVATE framegen)
    # Remote sessions with skipped captures, each a step of the ready times: real frames back on
    # vblanks within k_uTimelineStepFrames (3) of each, and no more one-refresh content steps than
    # the session's start and one re-align per step.
    add_test(NAME pacer_skipped_capture
        COMMAND framegen_pacer_replay "${CMAKE_CURRENT_SOURCE_DIR}/tests/data/remote-skipped-capture.events" 3 13)
    add_test(NAME pacer_steady
        COMMAND framegen_pacer_replay "${CMAKE_CURRENT_SOURCE_DIR}/tests/data/remote-steady.events" 3 4)
    # A remote session planned with the guest's ready need, three skipped captures: no run off the
    # half step past k_uTimelineStepFrames, and content steps a refresh off only at the three
    # session starts and, per skip, at the skip itself and its re-align.
    add_test(NAME pacer_ready_need
        COMMAND framegen_pacer_replay "${CMAKE_CURRENT_SOURCE_DIR}/tests/data/remote-ready-need.events" 3 9)
    # Gamescope's own frame generation, ready times commits' and arrivals captures': no start-up ramp.
    add_test(NAME pacer_gamescope_ffplay
        COMMAND framegen_pacer_replay "${CMAKE_CURRENT_SOURCE_DIR}/tests/data/gamescope-ffplay.events" 3 2)
    # A lasting step of the arrivals or the ready times re-aligns once; a single late frame moves nothing.
    add_executable(framegen_pacer_steps tests/FramePacerSteps.cpp)
    target_link_libraries(framegen_pacer_steps PRIVATE framegen)
    add_test(NAME pacer_steps COMMAND framegen_pacer_steps)
    # Every generated output is due at least the needed ready time after its real frame arrives,
    # at every arrival phase against the vblanks, for needs from none to a refresh; a falling need
    # steps the delay down once, to a run's at the lower need.
    add_executable(framegen_pacer_first_output tests/FramePacerFirstOutput.cpp)
    target_link_libraries(framegen_pacer_first_output PRIVATE framegen)
    add_test(NAME pacer_first_output COMMAND framegen_pacer_first_output)
endif()

include(GNUInstallDirs)
install(TARGETS framegen EXPORT framegenTargets ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR})
install(DIRECTORY include/framegen DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
install(FILES LICENSE DESTINATION ${CMAKE_INSTALL_DATADIR}/licenses/framegen)
install(FILES "${FRAMEGEN_DXBC_SPIRV_DIR}/LICENSE" DESTINATION ${CMAKE_INSTALL_DATADIR}/licenses/framegen
    RENAME LICENSE.dxbc-spirv)
install(EXPORT framegenTargets NAMESPACE framegen:: DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/framegen)
file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/framegenConfig.cmake" [=[
include(CMakeFindDependencyMacro)
find_dependency(Vulkan)
include("${CMAKE_CURRENT_LIST_DIR}/framegenTargets.cmake")
]=])
install(FILES "${CMAKE_CURRENT_BINARY_DIR}/framegenConfig.cmake" DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/framegen)
