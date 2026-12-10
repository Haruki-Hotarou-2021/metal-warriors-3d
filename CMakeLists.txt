cmake_minimum_required(VERSION 3.14)
project(MetalWarriors3D C)
set(CMAKE_C_STANDARD 99)

# Plataformas: Desktop (padrao) | -DPLATFORM=Web (emcmake) | -DPLATFORM=Android (via Gradle)
include(FetchContent)
set(BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(BUILD_GAMES OFF CACHE BOOL "" FORCE)
FetchContent_Declare(raylib GIT_REPOSITORY https://github.com/raysan5/raylib.git GIT_TAG 5.5 GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(raylib)

if (ANDROID)
    set(GLUE ${CMAKE_ANDROID_NDK}/sources/android/native_app_glue)
    add_library(metalwarriors SHARED src/main.c ${GLUE}/android_native_app_glue.c)
    target_include_directories(metalwarriors PRIVATE ${GLUE})
    target_link_libraries(metalwarriors raylib log android EGL GLESv2 OpenSLES dl m)
    set_target_properties(metalwarriors PROPERTIES LINK_FLAGS "-u ANativeActivity_onCreate")
elseif (EMSCRIPTEN)
    add_executable(metalwarriors src/main.c)
    target_link_libraries(metalwarriors raylib)
    set_target_properties(metalwarriors PROPERTIES OUTPUT_NAME "index" SUFFIX ".html")
    target_link_options(metalwarriors PRIVATE -sUSE_GLFW=3 -sALLOW_MEMORY_GROWTH=1 -sINITIAL_MEMORY=134217728
        --shell-file ${CMAKE_SOURCE_DIR}/web/shell.html
        --preload-file ${CMAKE_SOURCE_DIR}/assets@assets)
else()
    add_executable(metalwarriors src/main.c)
    target_link_libraries(metalwarriors raylib)
    # assets (modelo do piloto) ao lado do executavel
    add_custom_command(TARGET metalwarriors POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_SOURCE_DIR}/assets $<TARGET_FILE_DIR:metalwarriors>/assets)
    if (WIN32 AND NOT MSVC)
        target_link_options(metalwarriors PRIVATE -static)
    endif()
endif()
