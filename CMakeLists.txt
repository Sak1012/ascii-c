cmake_minimum_required(VERSION 3.16)

project(ascii_c
  VERSION 0.1.0
  LANGUAGES CXX
)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

include(FetchContent)

FetchContent_Declare(
  oatpp
  GIT_REPOSITORY https://github.com/oatpp/oatpp.git
  GIT_TAG 1.3.0
)

FetchContent_MakeAvailable(oatpp)

find_package(PkgConfig REQUIRED)
pkg_check_modules(FFMPEG REQUIRED IMPORTED_TARGET libavformat libavcodec libswscale libavutil)

set(SRC
  src/main.cpp
  src/config/AppComponent.hpp
  src/controller/AsciiController.hpp
  src/controller/StaticPageController.hpp
  src/service/AsciiService.hpp
  src/service/AsciiService.cpp
)

add_executable(ascii_c_backend ${SRC})
target_include_directories(ascii_c_backend PRIVATE src ${FFMPEG_INCLUDE_DIRS})
target_compile_options(ascii_c_backend PRIVATE ${FFMPEG_CFLAGS_OTHER})
target_link_libraries(ascii_c_backend PRIVATE oatpp PkgConfig::FFMPEG)

add_custom_target(run
  COMMAND ascii_c_backend
  DEPENDS ascii_c_backend
  WORKING_DIRECTORY ${CMAKE_BINARY_DIR}
)
