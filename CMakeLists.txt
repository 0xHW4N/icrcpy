cmake_minimum_required(VERSION 3.25)
project(icrcpy LANGUAGES C CXX RC)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(IOSM_DEPS "" CACHE PATH "Folder filled by scripts/setup-deps.sh")
add_compile_options(-Wall -Wextra)
add_compile_definitions(UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN _WIN32_WINNT=0x0A00)
add_link_options(-static)

find_package(SDL3 REQUIRED CONFIG PATHS ${IOSM_DEPS} NO_DEFAULT_PATH NO_CMAKE_FIND_ROOT_PATH)

add_library(iosm_core STATIC
  pc/src/bench.cpp
  pc/src/clipboard.cpp
  pc/src/decoder.cpp
  pc/src/geometry.cpp
  pc/src/input_mapper.cpp
  pc/src/options.cpp
  pc/src/screenshot.cpp
  pc/src/session.cpp
  pc/src/settings.cpp
  pc/src/socket.cpp
  pc/src/stats.cpp
  pc/src/status_text.cpp
  pc/src/strings.cpp
  pc/src/theme.cpp
  pc/src/ui_layout.cpp
  pc/src/ui_paint.cpp
  pc/src/usbmux.cpp
  pc/src/wake.cpp)
target_include_directories(iosm_core PUBLIC shared pc/src)
target_include_directories(iosm_core SYSTEM PUBLIC ${IOSM_DEPS}/include)
target_link_libraries(iosm_core PUBLIC ${IOSM_DEPS}/lib/libavcodec.a ${IOSM_DEPS}/lib/libavutil.a ws2_32 bcrypt gdi32 gdiplus
                      ole32 shell32 uuid)

add_executable(icrcpy WIN32 pc/src/main.cpp pc/src/window.cpp pc/res/icrcpy.rc)
set_source_files_properties(pc/res/icrcpy.rc PROPERTIES OBJECT_DEPENDS ${CMAKE_SOURCE_DIR}/pc/res/icrcpy.ico)
target_link_libraries(icrcpy PRIVATE iosm_core SDL3::SDL3-static dwmapi)
# Debug information would carry the paths of the computer it was built on.
target_link_options(icrcpy PRIVATE -s)

file(GLOB IOSM_TESTS CONFIGURE_DEPENDS pc/tests/*.cpp)
add_executable(icrcpy_tests ${IOSM_TESTS})
target_link_libraries(icrcpy_tests PRIVATE iosm_core)
