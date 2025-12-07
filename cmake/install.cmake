include(GNUInstallDirs)
set(INCLUDE_INSTALL_DIR ${CMAKE_INSTALL_INCLUDEDIR}/ostree
    CACHE PATH "Location of header files")
message("include: ${INCLUDE_INSTALL_DIR}")
install(TARGETS ostree-cpp
  EXPORT ostree-cpp
  LIBRARY
  PUBLIC_HEADER DESTINATION ${INCLUDE_INSTALL_DIR})
install(EXPORT ostree-cpp NAMESPACE ostree-cpp:: DESTINATION ${CMAKE_INSTALL_LIBDIR}/ostree-cpp)

if(false)
  include(CMakePackageConfigHelpers)
  configure_package_config_file(cmake/ostree-cppConfig.cmake.in
    ${CMAKE_CURRENT_BINARY_DIR}/ostree-cppConfig.cmake
    INSTALL_DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/ostree-cpp
    PATH_VARS INCLUDE_INSTALL_DIR)
endif()
