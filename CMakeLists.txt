cmake_minimum_required(VERSION 3.25)
project(SysMonitorUltimate VERSION 0.1.0 LANGUAGES CXX RC)
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
add_compile_definitions(UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN)
add_compile_options($<$<CXX_COMPILER_ID:MSVC>:/W4> $<$<CXX_COMPILER_ID:MSVC>:/utf-8> $<$<CXX_COMPILER_ID:MSVC>:/bigobj> $<$<CXX_COMPILER_ID:MSVC>:/permissive->)
add_compile_options($<$<CXX_COMPILER_ID:MSVC>:/sdl>)
add_compile_options($<$<CXX_COMPILER_ID:MSVC>:/guard:cf>)
add_link_options(
  $<$<CXX_COMPILER_ID:MSVC>:/guard:cf>
  $<$<CXX_COMPILER_ID:MSVC>:/DYNAMICBASE>
  $<$<CXX_COMPILER_ID:MSVC>:/HIGHENTROPYVA>
  $<$<CXX_COMPILER_ID:MSVC>:/NXCOMPAT>
  $<$<CXX_COMPILER_ID:MSVC>:/OPT:REF>
  $<$<CXX_COMPILER_ID:MSVC>:/OPT:ICF>
)
set(SDK_PATH "${CMAKE_SOURCE_DIR}/.winapp")
if(NOT EXISTS "${SDK_PATH}/selfcontained/resources.pri" OR NOT EXISTS "${SDK_PATH}/selfcontained/SysMonitorUltimate.pri")
  message(FATAL_ERROR "The merged WinUI resource index is missing. Run tools/bootstrap.ps1 or tools/prepare-runtime.ps1.")
endif()
add_executable(SysMonitorUltimate WIN32 src/main.cpp "${SDK_PATH}/app.local.manifest")
target_include_directories(SysMonitorUltimate SYSTEM PRIVATE "${SDK_PATH}/include")
target_link_directories(SysMonitorUltimate PRIVATE "${SDK_PATH}/lib/x64")
target_link_libraries(SysMonitorUltimate PRIVATE WindowsApp OneCoreUap Microsoft.WindowsAppRuntime)
add_custom_command(TARGET SysMonitorUltimate POST_BUILD COMMAND ${CMAKE_COMMAND} -E copy_directory "${SDK_PATH}/selfcontained" "$<TARGET_FILE_DIR:SysMonitorUltimate>")

add_library(SysMonPure STATIC
    src/core/metrics.cpp
    src/ui/localization.cpp
    src/ui/settings_store.cpp
    src/windows/smbios.cpp)
target_include_directories(SysMonPure PUBLIC src)
target_link_libraries(SysMonPure PUBLIC winsqlite3)

add_library(SysMonCore STATIC
    src/core/monitor.cpp src/core/history.cpp
    src/windows/collector.cpp src/windows/inventory.cpp src/windows/sensors.cpp
    ".tools/adlx/SDK/ADLXHelper/Windows/Cpp/ADLXHelper.cpp"
    ".tools/adlx/SDK/Platform/Windows/WinAPIs.cpp")
target_include_directories(SysMonCore PRIVATE ".tools/adlx" src)
target_link_libraries(SysMonCore PUBLIC SysMonPure pdh psapi iphlpapi dxgi wbemuuid ole32 oleaut32 wevtapi ws2_32 winsqlite3)
target_link_libraries(SysMonitorUltimate PRIVATE SysMonCore)
add_executable(SysMonitorProbe src/probe.cpp)
target_link_libraries(SysMonitorProbe PRIVATE SysMonCore)
add_executable(SysMonitorTests tests/core_tests.cpp)
target_link_libraries(SysMonitorTests PRIVATE SysMonCore)
add_executable(SysMonitorPureTests tests/pure_tests.cpp)
target_link_libraries(SysMonitorPureTests PRIVATE SysMonPure)
enable_testing()
add_test(NAME CoreTests COMMAND $<TARGET_FILE:SysMonitorTests>)
set_tests_properties(CoreTests PROPERTIES
  TIMEOUT 300
  LABELS "core"
  WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}")
add_test(NAME PureTests COMMAND $<TARGET_FILE:SysMonitorPureTests>)
set_tests_properties(PureTests PROPERTIES
  TIMEOUT 60
  LABELS "pure"
  WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}")
set(SYSMON_UI_SOURCES
    src/ui/dashboard.cpp src/ui/theme.cpp src/ui/process_icons.cpp
    src/ui/chart_widget.cpp src/ui/table_pool.cpp src/ui/pages_overview.cpp src/ui/pages_performance.cpp
    src/ui/pages_processes.cpp src/ui/pages_diagnostics.cpp src/ui/pages_inventory.cpp)
target_sources(SysMonitorUltimate PRIVATE ${SYSMON_UI_SOURCES} src/app.rc)

target_sources(SysMonCore PRIVATE src/windows/details.cpp)
target_sources(SysMonCore PRIVATE src/core/trace.cpp)
target_link_libraries(SysMonCore PUBLIC advapi32 tdh)
target_link_libraries(SysMonitorUltimate PRIVATE dwmapi shell32 comctl32)

# Optional read-only local Ryzen SDK bridge. AMD SDK files are never redistributed.
set(RYZEN_SDK "$ENV{ProgramFiles}/AMD/RyzenMasterSDK" CACHE PATH "Optional local Ryzen Master SDK")
if(EXISTS "${RYZEN_SDK}/include/ICPUEx.h" AND EXISTS "${RYZEN_SDK}/bin/Platform.dll")
  add_executable(SysMonitorRyzenHelper src/windows/ryzen_helper.cpp)
  target_include_directories(SysMonitorRyzenHelper SYSTEM PRIVATE "${RYZEN_SDK}/include")
  set_property(TARGET SysMonitorRyzenHelper PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()
target_sources(SysMonCore PRIVATE src/windows/ryzen_bridge.cpp)
target_sources(SysMonCore PRIVATE src/windows/advanced_inventory.cpp)
target_link_libraries(SysMonCore PUBLIC powrprof taskschd wlanapi)

if(EXISTS "${CMAKE_SOURCE_DIR}/.tools/nvml/nvml.h" AND EXISTS "${CMAKE_SOURCE_DIR}/.tools/igcl/include/igcl_api.h")
  target_sources(SysMonCore PRIVATE src/windows/other_gpu.cpp)
  target_include_directories(SysMonCore SYSTEM PRIVATE ".tools/nvml" ".tools/igcl/include")
  target_compile_definitions(SysMonCore PRIVATE SYSMON_OTHER_GPU=1)
endif()

target_link_libraries(SysMonitorUltimate PRIVATE gdi32)

target_sources(SysMonCore PRIVATE src/windows/frames.cpp)
if(EXISTS "${CMAKE_SOURCE_DIR}/.tools/presentmon/PresentMon.exe")
  add_custom_command(TARGET SysMonitorUltimate POST_BUILD COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_SOURCE_DIR}/.tools/presentmon/PresentMon.exe" "$<TARGET_FILE_DIR:SysMonitorUltimate>/PresentMon.exe")
  add_custom_command(TARGET SysMonitorUltimate POST_BUILD COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_SOURCE_DIR}/.tools/presentmon/LICENSE.txt" "$<TARGET_FILE_DIR:SysMonitorUltimate>/PresentMon-LICENSE.txt")
endif()
