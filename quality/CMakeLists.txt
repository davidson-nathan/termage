add_executable(quality_capture capture.c)
target_link_libraries(quality_capture PRIVATE termage_static ${TERMAGE_MATH_LIBRARY})
if(TERMAGE_SYSTEM_CODEC_LIBRARIES)
    target_link_libraries(quality_capture PRIVATE ${TERMAGE_SYSTEM_CODEC_LIBRARIES})
endif()
target_include_directories(quality_capture PRIVATE ${PROJECT_SOURCE_DIR}/include)
set_target_properties(quality_capture PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/quality"
    C_STANDARD ${TERMAGE_C_STANDARD} C_STANDARD_REQUIRED ON)
termage_apply_warnings(quality_capture)
