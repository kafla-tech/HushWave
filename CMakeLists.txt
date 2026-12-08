cmake_minimum_required(VERSION 3.16)
project(hushwave CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

add_executable(hushwave
  src/main.cpp
  src/app/app.cpp
  src/audio/player.cpp
  src/audio/tags.cpp
  src/audio/library.cpp
  src/terminal/canvas.cpp
  src/terminal/terminal.cpp
  src/ui/cover_art.cpp
  src/ui/widgets.cpp
  src/ui/folder_picker.cpp
  src/vendor/libs_impl.cpp
)

target_include_directories(hushwave PRIVATE src third_party)
target_compile_definitions(hushwave PRIVATE UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN)

if(MINGW)
  target_link_options(hushwave PRIVATE -static)
  target_link_libraries(hushwave PRIVATE ole32 winmm)
elseif(MSVC)
  target_compile_options(hushwave PRIVATE /utf-8)
endif()
