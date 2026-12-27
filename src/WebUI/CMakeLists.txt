cmake_minimum_required(VERSION 3.21)
project(NomadsWeb LANGUAGES CXX)
if(NOT WIN32 OR NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
  message(FATAL_ERROR "NomadsWeb requires Windows x64")
endif()
file(READ "${CMAKE_CURRENT_SOURCE_DIR}/demo.html" HTML)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS demo.html)
file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/Page.h" "constexpr char page[] = R\"NOMADS(${HTML})NOMADS\";\n")
add_executable(NomadsWeb WIN32 NomadsWeb.cpp)
target_compile_features(NomadsWeb PRIVATE cxx_std_20)
target_compile_options(NomadsWeb PRIVATE /utf-8)
target_compile_definitions(NomadsWeb PRIVATE UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN)
set_property(TARGET NomadsWeb PROPERTY MSVC_RUNTIME_LIBRARY MultiThreaded)
target_include_directories(NomadsWeb PRIVATE "${CEF_ROOT}" "${CMAKE_CURRENT_BINARY_DIR}")
target_link_libraries(NomadsWeb PRIVATE "${CEF_ROOT}/Release/libcef.lib" "${CEF_ROOT}/build/libcef_dll_wrapper/Release/libcef_dll_wrapper.lib" d3d11 dxgi shlwapi comctl32 rpcrt4 winmm)
add_custom_command(TARGET NomadsWeb POST_BUILD
  COMMAND ${CMAKE_COMMAND} -E copy_directory "${CEF_ROOT}/Release" "$<TARGET_FILE_DIR:NomadsWeb>"
  COMMAND ${CMAKE_COMMAND} -E copy_directory "${CEF_ROOT}/Resources" "$<TARGET_FILE_DIR:NomadsWeb>"
  COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CEF_ROOT}/LICENSE.txt" "$<TARGET_FILE_DIR:NomadsWeb>")
