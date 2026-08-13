cmake_minimum_required(VERSION 4.0.0)
project(ostree-cpp)

set(CMAKE_CXX_STANDARD 23)

find_package(fmt)
find_package(PkgConfig)

pkg_search_module(giomm REQUIRED "giomm-2.4" IMPORTED_TARGET)
add_library(giomm ALIAS PkgConfig::giomm)

pkg_search_module(ostree REQUIRED "ostree-1" IMPORTED_TARGET)
add_library(ostree ALIAS PkgConfig::ostree)

add_library(ostree-cpp STATIC src/ostree.cpp src/commit.cpp)
target_link_libraries(ostree-cpp PUBLIC giomm ostree fmt)

target_include_directories(ostree-cpp PUBLIC
  $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
  $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>)
set_target_properties(ostree-cpp PROPERTIES PUBLIC_HEADER
  "include/ostree/ostree.hpp;include/ostree/fileinfo.hpp")

include(cmake/install.cmake)
