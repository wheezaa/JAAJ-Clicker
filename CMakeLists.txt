cmake_minimum_required(VERSION 3.25)

set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum macOS version")

if(WIN32)
    set(JAAJ_LANGUAGES CXX RC)
elseif(APPLE)
    set(JAAJ_LANGUAGES C CXX OBJCXX)
else()
    set(JAAJ_LANGUAGES C CXX)
endif()
project(JAAJClicker VERSION 4.4.0 LANGUAGES ${JAAJ_LANGUAGES})

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_OBJCXX_STANDARD 20)
set(CMAKE_OBJCXX_STANDARD_REQUIRED ON)
set(CMAKE_OBJCXX_EXTENSIONS OFF)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

if(APPLE)
    add_compile_options($<$<COMPILE_LANGUAGE:CXX,OBJCXX>:-fexperimental-library>)
    add_link_options(-fexperimental-library)
endif()

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

set(IMGUI_DIR ${CMAKE_SOURCE_DIR}/external/imgui)
set(IMGUI_SOURCES
    ${IMGUI_DIR}/imgui.cpp
    ${IMGUI_DIR}/imgui_draw.cpp
    ${IMGUI_DIR}/imgui_tables.cpp
    ${IMGUI_DIR}/imgui_widgets.cpp
    ${IMGUI_DIR}/imgui_demo.cpp
)

set(APP_SOURCES
    src/core/FightTracker.cpp
    src/core/Release.cpp
    src/core/Sha256.cpp
    src/core/Updater.cpp
    src/core/State.cpp
    src/core/Target.cpp
    src/core/Input.cpp
    src/core/Jitter.cpp
    src/core/Clicker.cpp
    src/core/GameLink.cpp
    src/core/Profiles.cpp
    src/core/Rhythm.cpp
    src/core/Simulation.cpp
    src/core/SprintReset.cpp
    src/core/ProfileCode.cpp
    src/config/Clicks.cpp
    src/config/Config.cpp
    src/config/Ini.cpp
    src/ui/Theme.cpp
    src/ui/Strings.cpp
    src/ui/Gui.cpp
)

enable_testing()
add_executable(JAAJTests
    tests/Tests.cpp
    src/config/Clicks.cpp
    src/config/Ini.cpp
    src/core/FightTracker.cpp
    src/core/Release.cpp
    src/core/Sha256.cpp
    src/core/ProfileCode.cpp
    src/core/Profiles.cpp
    src/core/State.cpp
    src/core/Rhythm.cpp
    src/core/Simulation.cpp
)

add_executable(JAAJClickerTests
    tests/ClickerTests.cpp
    src/core/Clicker.cpp
    src/core/FightTracker.cpp
    src/core/Jitter.cpp
    src/core/Rhythm.cpp
    src/core/Simulation.cpp
    src/core/SprintReset.cpp
    src/core/State.cpp
    src/core/Target.cpp
)
set(THREADS_PREFER_PTHREAD_FLAG ON)
find_package(Threads REQUIRED)
target_link_libraries(JAAJClickerTests PRIVATE Threads::Threads)

foreach(suite JAAJTests JAAJClickerTests)
    target_include_directories(${suite} PRIVATE ${CMAKE_SOURCE_DIR}/src)
    if(MSVC)
        target_compile_definitions(${suite} PRIVATE NOMINMAX)
        target_compile_options(${suite} PRIVATE /utf-8 /W4 /permissive-)
    else()
        target_compile_options(${suite} PRIVATE -Wall -Wextra)
    endif()
    add_test(NAME ${suite} COMMAND ${suite})
endforeach()

if(WIN32)
    add_library(imgui STATIC
        ${IMGUI_SOURCES}
        ${IMGUI_DIR}/backends/imgui_impl_win32.cpp
        ${IMGUI_DIR}/backends/imgui_impl_dx11.cpp
    )
    target_include_directories(imgui SYSTEM PUBLIC ${IMGUI_DIR} ${IMGUI_DIR}/backends)
    target_compile_definitions(imgui PUBLIC UNICODE _UNICODE)
    target_compile_options(imgui PRIVATE /utf-8 /guard:cf)

    set(PAYLOAD_DIR ${CMAKE_BINARY_DIR}/payload/$<CONFIG>)
    add_library(JAAJPayload SHARED src/payload/Session.cpp src/payload/EntryWin32.cpp)
    target_include_directories(JAAJPayload PRIVATE ${CMAKE_SOURCE_DIR}/src)
    target_include_directories(JAAJPayload SYSTEM PRIVATE ${CMAKE_SOURCE_DIR}/external ${CMAKE_SOURCE_DIR}/external/jni/win32)
    target_compile_definitions(JAAJPayload PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX UNICODE _UNICODE)
    target_compile_options(JAAJPayload PRIVATE /utf-8 /W4 /permissive- /guard:cf)
    target_link_options(JAAJPayload PRIVATE /guard:cf /CETCOMPAT)
    set_target_properties(JAAJPayload PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${PAYLOAD_DIR})

    add_executable(JAAJClicker WIN32
        ${APP_SOURCES}
        src/app/WinMain.cpp
        src/platform/Windows.cpp
        src/core/InjectorWin32.cpp
        src/core/ResourcesWin32.cpp
        resources/app.rc
    )
    target_include_directories(JAAJClicker PRIVATE
        ${CMAKE_SOURCE_DIR}/src
        ${CMAKE_SOURCE_DIR}/resources
        ${CMAKE_SOURCE_DIR}/assets
        ${PAYLOAD_DIR}
    )
    add_dependencies(JAAJClicker JAAJPayload)
    target_compile_definitions(JAAJClicker PRIVATE
        WIN32_LEAN_AND_MEAN
        NOMINMAX
        JAAJ_VERSION_MAJOR=${PROJECT_VERSION_MAJOR}
        JAAJ_VERSION_MINOR=${PROJECT_VERSION_MINOR}
        JAAJ_VERSION_PATCH=${PROJECT_VERSION_PATCH}
    )
    target_compile_options(JAAJClicker PRIVATE $<$<COMPILE_LANGUAGE:CXX>:/utf-8 /W4 /permissive- /guard:cf>)
    target_link_options(JAAJClicker PRIVATE /guard:cf /CETCOMPAT)
    target_link_libraries(JAAJClicker PRIVATE imgui d3d11 dxgi winmm dwmapi winhttp)
    target_compile_definitions(JAAJClicker PRIVATE JAAJ_VERSION="${PROJECT_VERSION}")
    set_target_properties(JAAJClicker PROPERTIES OUTPUT_NAME "JAAJ Clicker")
    return()
endif()

option(JAAJ_BUNDLE_SDL "Build SDL3 from source and link it statically" ${APPLE})

if(NOT JAAJ_BUNDLE_SDL)
    find_package(SDL3 CONFIG QUIET)
endif()
if(NOT TARGET SDL3::SDL3)
    include(FetchContent)
    set(SDL_SHARED OFF CACHE BOOL "" FORCE)
    set(SDL_STATIC ON CACHE BOOL "" FORCE)
    set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
    set(SDL_EXAMPLES OFF CACHE BOOL "" FORCE)
    set(SDL_TESTS OFF CACHE BOOL "" FORCE)
    set(SDL_INSTALL OFF CACHE BOOL "" FORCE)
    FetchContent_Declare(SDL3
        GIT_REPOSITORY https://github.com/libsdl-org/SDL.git
        GIT_TAG        release-3.4.22
        GIT_SHALLOW    TRUE
        SYSTEM
    )
    FetchContent_MakeAvailable(SDL3)
endif()

set(WARNINGS -Wall -Wextra)
find_library(RT_LIBRARY rt)

add_library(imgui STATIC
    ${IMGUI_SOURCES}
    ${IMGUI_DIR}/backends/imgui_impl_sdl3.cpp
    ${IMGUI_DIR}/backends/imgui_impl_sdlrenderer3.cpp
)
target_include_directories(imgui SYSTEM PUBLIC ${IMGUI_DIR} ${IMGUI_DIR}/backends)
target_link_libraries(imgui PUBLIC SDL3::SDL3)

add_library(JAAJPayload MODULE src/payload/Session.cpp src/payload/EntryPosix.cpp)
target_include_directories(JAAJPayload PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_include_directories(JAAJPayload SYSTEM PRIVATE ${CMAKE_SOURCE_DIR}/external ${CMAKE_SOURCE_DIR}/external/jni/unix)
target_compile_options(JAAJPayload PRIVATE ${WARNINGS})
target_link_libraries(JAAJPayload PRIVATE Threads::Threads)
set_target_properties(JAAJPayload PROPERTIES
    PREFIX ""
    CXX_VISIBILITY_PRESET hidden
    VISIBILITY_INLINES_HIDDEN ON
    POSITION_INDEPENDENT_CODE ON
)
if(APPLE)
    set_target_properties(JAAJPayload PROPERTIES SUFFIX ".dylib" OSX_ARCHITECTURES "arm64;x86_64")
else()
    target_compile_options(JAAJPayload PRIVATE -ffunction-sections -fdata-sections)
    target_link_options(JAAJPayload PRIVATE
        -static-libstdc++ -static-libgcc
        -Wl,--exclude-libs,ALL -Wl,--gc-sections -Wl,--no-undefined
        $<$<CONFIG:Release,MinSizeRel>:-s>
    )
    if(RT_LIBRARY)
        target_link_libraries(JAAJPayload PRIVATE ${RT_LIBRARY})
    endif()
endif()

set(EMBEDDED_SOURCE ${CMAKE_BINARY_DIR}/generated/Embedded.cpp)
set(EMBEDDED_FILES
    ${CMAKE_SOURCE_DIR}/assets/fonts/Rubik-Regular.ttf
    ${CMAKE_SOURCE_DIR}/assets/fonts/Rubik-Medium.ttf
    ${CMAKE_SOURCE_DIR}/assets/fonts/Jersey10-Regular.ttf
)
add_custom_command(
    OUTPUT ${EMBEDDED_SOURCE}
    COMMAND ${CMAKE_COMMAND} -E make_directory ${CMAKE_BINARY_DIR}/generated
    COMMAND ${CMAKE_COMMAND}
        -DOUTPUT=${EMBEDDED_SOURCE}
        "-DFILES=kFontRegular=${CMAKE_SOURCE_DIR}/assets/fonts/Rubik-Regular.ttf|kFontMedium=${CMAKE_SOURCE_DIR}/assets/fonts/Rubik-Medium.ttf|kFontPixel=${CMAKE_SOURCE_DIR}/assets/fonts/Jersey10-Regular.ttf|kPayload=$<TARGET_FILE:JAAJPayload>"
        -P ${CMAKE_SOURCE_DIR}/cmake/Embed.cmake
    DEPENDS ${CMAKE_SOURCE_DIR}/cmake/Embed.cmake ${EMBEDDED_FILES} JAAJPayload
    COMMENT "Embedding the fonts and the payload"
    VERBATIM
)

if(APPLE)
    set(PLATFORM_SOURCE src/platform/MacOS.mm)
    set(APP_ICON ${CMAKE_SOURCE_DIR}/assets/logo.icns)
    set_source_files_properties(${APP_ICON} PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
else()
    set(PLATFORM_SOURCE src/platform/Linux.cpp)
endif()

add_executable(JAAJClicker
    ${APP_SOURCES}
    src/app/SdlMain.cpp
    src/platform/SdlSound.cpp
    ${PLATFORM_SOURCE}
    src/core/InjectorPosix.cpp
    src/core/ResourcesEmbedded.cpp
    ${EMBEDDED_SOURCE}
    ${APP_ICON}
)
target_include_directories(JAAJClicker PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_compile_definitions(JAAJClicker PRIVATE JAAJ_VERSION="${PROJECT_VERSION}")
target_compile_options(JAAJClicker PRIVATE $<$<COMPILE_LANGUAGE:CXX,OBJCXX>:${WARNINGS}>)
target_link_libraries(JAAJClicker PRIVATE imgui SDL3::SDL3 Threads::Threads)

if(APPLE)
    set_source_files_properties(src/platform/MacOS.mm PROPERTIES COMPILE_OPTIONS "-fobjc-arc")
    target_link_libraries(JAAJClicker PRIVATE
        "-framework AppKit"
        "-framework ApplicationServices"
        "-framework Carbon"
        "-framework CoreFoundation"
        "-framework IOKit"
    )
    set_target_properties(JAAJClicker PROPERTIES
        OUTPUT_NAME "JAAJ Clicker"
        MACOSX_BUNDLE ON
        MACOSX_BUNDLE_INFO_PLIST ${CMAKE_SOURCE_DIR}/cmake/Info.plist.in
        MACOSX_BUNDLE_BUNDLE_NAME "JAAJ Clicker"
        MACOSX_BUNDLE_ICON_FILE logo.icns
        MACOSX_BUNDLE_GUI_IDENTIFIER "io.github.wheezaa.JAAJClicker"
        MACOSX_BUNDLE_SHORT_VERSION_STRING ${PROJECT_VERSION}
        MACOSX_BUNDLE_BUNDLE_VERSION ${PROJECT_VERSION}
    )
else()
    find_package(X11 REQUIRED COMPONENTS Xi Xtst Xfixes)
    target_link_libraries(JAAJClicker PRIVATE X11::X11 X11::Xi X11::Xtst X11::Xfixes ${CMAKE_DL_LIBS})
    if(RT_LIBRARY)
        target_link_libraries(JAAJClicker PRIVATE ${RT_LIBRARY})
    endif()
    set_target_properties(JAAJClicker PROPERTIES OUTPUT_NAME "jaaj-clicker")
endif()
