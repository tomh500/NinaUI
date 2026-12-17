# 开发用 overlay 直接编译当前工作树。vcpkg 的端口哈希不包含上层目录的源码，
# 因此需要用 --editable 绕过二进制缓存。修改源码后在新的安装目录中验证。
if(NOT _VCPKG_EDITABLE)
    message(FATAL_ERROR "This local port builds the checkout. Use vcpkg install --classic --editable --overlay-ports=ports ninaui in a fresh install root.")
endif()

get_filename_component(SOURCE_PATH "${CMAKE_CURRENT_LIST_DIR}/../.." ABSOLUTE)
if(NOT EXISTS "${SOURCE_PATH}/include/NinaUI")
    message(FATAL_ERROR "Use the ports directory inside a NinaUI source checkout.")
endif()

vcpkg_check_linkage(ONLY_STATIC_LIBRARY)
vcpkg_check_features(
    OUT_FEATURE_OPTIONS feature_options
    FEATURES
        modern NINA_BUILD_MODERN
)

# Windows 由 MSVC 构建，Linux 使用系统提供的 GTK、Cairo 和 Pango。
vcpkg_cmake_configure(
    SOURCE_PATH "${SOURCE_PATH}"
    OPTIONS
        ${feature_options}
        -DNINA_CXX_STANDARD=17
        -DNINA_BUILD_TESTS=OFF
        -DNINA_BUILD_EXAMPLES=OFF
        -DNINA_API_ONLY=OFF
)
vcpkg_cmake_install()

# 保留一份头文件和指南，合并两种配置的导入目标，Debug 链接 debug/lib。
vcpkg_cmake_config_fixup(PACKAGE_NAME NinaUI)
file(REMOVE_RECURSE "${CURRENT_PACKAGES_DIR}/debug/include" "${CURRENT_PACKAGES_DIR}/debug/share")
vcpkg_install_copyright(FILE_LIST "${SOURCE_PATH}/LICENSE")
file(INSTALL "${CMAKE_CURRENT_LIST_DIR}/usage" DESTINATION "${CURRENT_PACKAGES_DIR}/share/${PORT}")
