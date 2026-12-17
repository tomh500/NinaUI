add_library(nina_modern STATIC src/button.cpp)
add_library(NinaUI::Modern ALIAS nina_modern)
set_target_properties(nina_modern PROPERTIES OUTPUT_NAME NinaModern EXPORT_NAME Modern)
target_link_libraries(nina_modern PUBLIC NinaUI::NinaUI)
target_include_directories(nina_modern PUBLIC
    "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>"
    "$<INSTALL_INTERFACE:include>")
if(NINA_STANDALONE)
    set_target_properties(nina_modern PROPERTIES CXX_STANDARD ${NINA_CXX_STANDARD}
                          CXX_STANDARD_REQUIRED YES CXX_EXTENSIONS NO)
    install(TARGETS nina_modern EXPORT NinaUITargets ARCHIVE DESTINATION lib)
    install(FILES include/NinaModern DESTINATION include)
endif()
