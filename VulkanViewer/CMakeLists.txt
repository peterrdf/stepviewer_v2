cmake_minimum_required(VERSION 3.24)
project(VulkanViewer LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release)
endif()

get_filename_component(REPO_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/.." ABSOLUTE)

if(MSVC)
    if(NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
        message(FATAL_ERROR "Only 64-bit builds are supported.")
    endif()
    # _WINDOWS switches the shared sources to their MFC code paths; this viewer does not use MFC.
    string(REPLACE "/D_WINDOWS" "" CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS}")
    string(REPLACE "/D_WINDOWS" "" CMAKE_C_FLAGS "${CMAKE_C_FLAGS}")
    set(DEFAULT_IFCENGINE "${REPO_ROOT}/stepengine/lib/x64/ifcengine.lib")
else()
    set(DEFAULT_IFCENGINE "")
endif()

set(IFCENGINE_LIBRARY "${DEFAULT_IFCENGINE}" CACHE FILEPATH "ifcengine library (ifcengine.lib or libifcengine.so)")
if(NOT EXISTS "${IFCENGINE_LIBRARY}")
    message(FATAL_ERROR "Set -DIFCENGINE_LIBRARY=/path/to/libifcengine.so")
endif()

find_package(Vulkan REQUIRED)
find_package(OpenGL REQUIRED)
find_program(GLSLC glslc HINTS "$ENV{VULKAN_SDK}/bin" "$ENV{VULKAN_SDK}/Bin" REQUIRED)

include(FetchContent)

find_package(glfw3 3.3 QUIET)
if(NOT glfw3_FOUND)
    set(GLFW_BUILD_DOCS OFF CACHE BOOL "" FORCE)
    set(GLFW_BUILD_TESTS OFF CACHE BOOL "" FORCE)
    set(GLFW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
    FetchContent_Declare(glfw GIT_REPOSITORY https://github.com/glfw/glfw.git GIT_TAG 3.4 GIT_SHALLOW ON)
    FetchContent_MakeAvailable(glfw)
endif()

FetchContent_Declare(imgui GIT_REPOSITORY https://github.com/ocornut/imgui.git GIT_TAG v1.91.9b-docking GIT_SHALLOW ON)
FetchContent_MakeAvailable(imgui)

add_library(imgui STATIC
    ${imgui_SOURCE_DIR}/imgui.cpp
    ${imgui_SOURCE_DIR}/imgui_draw.cpp
    ${imgui_SOURCE_DIR}/imgui_tables.cpp
    ${imgui_SOURCE_DIR}/imgui_widgets.cpp
    ${imgui_SOURCE_DIR}/backends/imgui_impl_glfw.cpp
    ${imgui_SOURCE_DIR}/backends/imgui_impl_vulkan.cpp)
target_include_directories(imgui PUBLIC ${imgui_SOURCE_DIR} ${imgui_SOURCE_DIR}/backends)
target_link_libraries(imgui PUBLIC Vulkan::Vulkan glfw)

# Parsing, model structure and property logic shared with the MFC viewers (compiled unmodified)
set(CORE_NAMES
    _ap_mvc _attribute _entity _geometry _mvc
    _ifc_geometry _ifc_instance _ifc_model _ifc_model_structure _ifc_property _ifc_unit
    _ap242_draughting_model _ap242_geometry _ap242_instance _ap242_model _ap242_model_structure
    _ap242_product_definition _ap242_property)
list(TRANSFORM CORE_NAMES PREPEND "${REPO_ROOT}/include/")
list(TRANSFORM CORE_NAMES APPEND ".cpp")

set(ZIP_NAMES adler32 crc32 gzlib gzread inffast inflate inftrees zip zutil)
list(TRANSFORM ZIP_NAMES PREPEND "${REPO_ROOT}/zip/")
list(TRANSFORM ZIP_NAMES APPEND ".c")

add_library(viewer_core STATIC ${CORE_NAMES} ${ZIP_NAMES} "${REPO_ROOT}/include/stb/stb_image.cpp")
target_include_directories(viewer_core PUBLIC
    "${REPO_ROOT}/include"
    "${REPO_ROOT}/stepengine/include"
    "${REPO_ROOT}/STEPViewer/IDS/parser"
    "${REPO_ROOT}/zip")
target_compile_definitions(viewer_core PUBLIC GLEW_STATIC)
target_link_libraries(viewer_core PUBLIC "${IFCENGINE_LIBRARY}" OpenGL::GL)
if(MSVC)
    target_compile_definitions(viewer_core PUBLIC WIN64 NOMINMAX _CRT_SECURE_NO_WARNINGS)
    target_link_libraries(viewer_core PUBLIC "${REPO_ROOT}/glew-2.3.1/lib/Release/x64/glew32s.lib")
else()
    find_package(Threads REQUIRED)
    target_compile_options(viewer_core PRIVATE -w)
    target_link_libraries(viewer_core PUBLIC Threads::Threads ${CMAKE_DL_LIBS})
endif()

set(SHADER_HEADERS)
foreach(SHADER scene.vert scene.frag)
    string(REPLACE "." "_" SHADER_NAME ${SHADER})
    set(SHADER_HEADER "${CMAKE_CURRENT_BINARY_DIR}/shaders/${SHADER_NAME}.h")
    add_custom_command(
        OUTPUT "${SHADER_HEADER}"
        COMMAND ${CMAKE_COMMAND} -E make_directory "${CMAKE_CURRENT_BINARY_DIR}/shaders"
        COMMAND ${GLSLC} -mfmt=c "${CMAKE_CURRENT_SOURCE_DIR}/shaders/${SHADER}" -o "${SHADER_HEADER}"
        DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/shaders/${SHADER}")
    list(APPEND SHADER_HEADERS "${SHADER_HEADER}")
endforeach()

add_executable(VulkanViewer
    src/main.cpp
    src/document.cpp
    src/properties.cpp
    src/scene.cpp
    src/renderer.cpp
    src/ui.cpp
    ${SHADER_HEADERS})
target_include_directories(VulkanViewer PRIVATE src "${CMAKE_CURRENT_BINARY_DIR}" "${REPO_ROOT}/glm")
target_link_libraries(VulkanViewer PRIVATE viewer_core imgui Vulkan::Vulkan glfw)

if(WIN32)
    add_custom_command(TARGET VulkanViewer POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different "${REPO_ROOT}/x64/Release_ifcengine/ifcengine.dll" $<TARGET_FILE_DIR:VulkanViewer>)
endif()

enable_testing()
add_test(NAME load_multiple_ifc_and_step
    COMMAND VulkanViewer --dump
        "${CMAKE_CURRENT_SOURCE_DIR}/tests/wall.ifc"
        "${CMAKE_CURRENT_SOURCE_DIR}/tests/part.stp")
set_tests_properties(load_multiple_ifc_and_step PROPERTIES
    PASS_REGULAR_EXPRESSION "models=2 triangles=[1-9].*IfcWall.*GlobalId.*Pset_Test.*Reference = W-01.*product_definition.*name = material.*value = Steel")
