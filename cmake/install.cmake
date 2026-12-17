include(CMakePackageConfigHelpers)
set(nina_destination "share/NinaUI")
configure_package_config_file(cmake/NinaUIConfig.cmake.in
    "${CMAKE_CURRENT_BINARY_DIR}/NinaUIConfig.cmake" INSTALL_DESTINATION "${nina_destination}")
write_basic_package_version_file("${CMAKE_CURRENT_BINARY_DIR}/NinaUIConfigVersion.cmake"
    VERSION "${PROJECT_VERSION}" COMPATIBILITY SameMinorVersion)
install(FILES include/NinaUI include/NinaUI.h DESTINATION include)
install(DIRECTORY include/nina/compat include/nina/core include/nina/graphics include/nina/widgets
        DESTINATION include/nina FILES_MATCHING PATTERN "*.h")
install(FILES include/nina/native.h DESTINATION include/nina)
install(FILES README.rst CHANGELOG.rst DESTINATION "${nina_destination}")
install(FILES output/pdf/NinaUI-Guide-zh-CN.pdf DESTINATION "${nina_destination}/output/pdf")
install(FILES docs/guide.zh-CN.rst docs/coverage.zh-CN.rst DESTINATION "${nina_destination}/docs")
install(DIRECTORY examples/ DESTINATION "${nina_destination}/examples"
        FILES_MATCHING PATTERN "*.cpp" PATTERN "*.h" PATTERN "modern" EXCLUDE)
if(NINA_BUILD_MODERN)
    install(DIRECTORY examples/modern DESTINATION "${nina_destination}/examples"
            FILES_MATCHING PATTERN "*.cpp" PATTERN "*.h")
endif()
install(FILES tests/consumer/CMakeLists.txt tests/consumer/main.cpp
        DESTINATION "${nina_destination}/tests/consumer")
install(TARGETS NinaUI nina_native EXPORT NinaUITargets ARCHIVE DESTINATION lib)
install(EXPORT NinaUITargets NAMESPACE NinaUI:: DESTINATION "${nina_destination}")
install(FILES "${CMAKE_CURRENT_BINARY_DIR}/NinaUIConfig.cmake"
              "${CMAKE_CURRENT_BINARY_DIR}/NinaUIConfigVersion.cmake" LICENSE
        DESTINATION "${nina_destination}")
