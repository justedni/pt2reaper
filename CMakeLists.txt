cmake_minimum_required(VERSION 3.16)
project(pt2reaper VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# libptformat (LGPL-2.1), the Pro Tools session parser used by Ardour, from
# the justedni fork (branch pt2reaper-features), which adds what pt2reaper
# needs, until those changes are merged upstream.
include(FetchContent)
FetchContent_Declare(ptformat
    GIT_REPOSITORY https://github.com/justedni/ptformat.git
    GIT_TAG 87ba6402f09b9c9287ad84fe760bc753696cbfce)
FetchContent_MakeAvailable(ptformat)

add_library(ptformat STATIC ${ptformat_SOURCE_DIR}/ptformat.cc)
target_include_directories(ptformat SYSTEM PUBLIC ${ptformat_SOURCE_DIR})
if(MSVC)
    target_compile_options(ptformat PRIVATE /W0)
else()
    target_compile_options(ptformat PRIVATE -w)
endif()

set(SOURCES
    src/clips.cpp
    src/clips.h
    src/colors.cpp
    src/colors.h
    src/config.h
    src/finder.cpp
    src/finder.h
    src/media.cpp
    src/media.h
    src/sd2.cpp
    src/sd2.h
    src/session.cpp
    src/session.h
    src/stats.h
    src/util.cpp
    src/util.h
)

set(REAPER_SOURCES
    src/reaper/config.h
    src/reaper/convert.cpp
    src/reaper/convert.h
    src/reaper/items.cpp
    src/reaper/items.h
    src/reaper/rpp.cpp
    src/reaper/rpp.h
    src/reaper/tracks.cpp
    src/reaper/tracks.h
)

set(CLI_SOURCES
    src/pt2reaper.cpp
)

add_library(${PROJECT_NAME}_core STATIC
    ${SOURCES}
    ${REAPER_SOURCES}
)

target_include_directories(${PROJECT_NAME}_core PUBLIC src)
target_compile_definitions(${PROJECT_NAME}_core PUBLIC PT2REAPER_VERSION="${PROJECT_VERSION}")
target_link_libraries(${PROJECT_NAME}_core PUBLIC ptformat)

add_executable(${PROJECT_NAME}
    ${CLI_SOURCES}
)

target_link_libraries(${PROJECT_NAME} PRIVATE ${PROJECT_NAME}_core)

foreach(TARGET_NAME ${PROJECT_NAME}_core ${PROJECT_NAME})
    if(MSVC)
        target_compile_options(${TARGET_NAME} PRIVATE /W4 /utf-8)
    else()
        target_compile_options(${TARGET_NAME} PRIVATE -Wall -Wextra)
    endif()
endforeach()

source_group("src" FILES ${SOURCES} ${CLI_SOURCES})
source_group("src/reaper" FILES ${REAPER_SOURCES})

# pt2reaper_gui is built when Qt 6 is found.
# Point CMake at Qt with -DCMAKE_PREFIX_PATH
option(PT2REAPER_GUI "Build the Qt UI when Qt 6 is found" ON)
if(PT2REAPER_GUI)
    find_package(Qt6 QUIET COMPONENTS Core Gui Widgets)
endif()

if(PT2REAPER_GUI AND Qt6_FOUND)
    set(GUI_SOURCES
        gui/main.cpp
        gui/MainWindow.cpp
        gui/MainWindow.h
        gui/MainWindow.ui
        gui/Worker.cpp
        gui/Worker.h
    )

    add_executable(${PROJECT_NAME}_gui
        ${GUI_SOURCES}
    )

    set_target_properties(${PROJECT_NAME}_gui PROPERTIES
        AUTOMOC ON
        AUTOUIC ON
    )

    target_link_libraries(${PROJECT_NAME}_gui PRIVATE
        ${PROJECT_NAME}_core
        Qt6::Core
        Qt6::Gui
        Qt6::Widgets
    )

    if(MSVC)
        target_compile_options(${PROJECT_NAME}_gui PRIVATE /W4 /utf-8)
    else()
        target_compile_options(${PROJECT_NAME}_gui PRIVATE -Wall -Wextra)
    endif()

    source_group("gui" FILES ${GUI_SOURCES})

    if(WIN32)
        set_target_properties(${PROJECT_NAME}_gui PROPERTIES WIN32_EXECUTABLE ON)
        get_target_property(QT_CORE_DLL Qt6::Core IMPORTED_LOCATION_RELEASE)
        get_filename_component(QT_BIN_DIR "${QT_CORE_DLL}" DIRECTORY)
        get_filename_component(QT_INSTALL_DIR "${QT_BIN_DIR}" DIRECTORY)
        set(QT_DEBUG_SUFFIX $<$<CONFIG:Debug>:d>)

        foreach(QT_DLL Qt6Core Qt6Gui Qt6Widgets)
            add_custom_command(TARGET ${PROJECT_NAME}_gui POST_BUILD
                COMMAND ${CMAKE_COMMAND} -E copy_if_different
                    "${QT_BIN_DIR}/${QT_DLL}${QT_DEBUG_SUFFIX}.dll"
                    "$<TARGET_FILE_DIR:${PROJECT_NAME}_gui>/"
            )
        endforeach()

        add_custom_command(TARGET ${PROJECT_NAME}_gui POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:${PROJECT_NAME}_gui>/platforms"
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "${QT_INSTALL_DIR}/plugins/platforms/qwindows${QT_DEBUG_SUFFIX}.dll"
                "$<TARGET_FILE_DIR:${PROJECT_NAME}_gui>/platforms/"
            COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:${PROJECT_NAME}_gui>/styles"
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "${QT_INSTALL_DIR}/plugins/styles/qmodernwindowsstyle${QT_DEBUG_SUFFIX}.dll"
                "$<TARGET_FILE_DIR:${PROJECT_NAME}_gui>/styles/"
        )
    endif()

    if(APPLE)
        set_target_properties(${PROJECT_NAME}_gui PROPERTIES
            MACOSX_BUNDLE ON
            MACOSX_BUNDLE_GUI_IDENTIFIER io.github.justedni.pt2reaper
            MACOSX_BUNDLE_BUNDLE_VERSION ${PROJECT_VERSION}
            MACOSX_BUNDLE_SHORT_VERSION_STRING ${PROJECT_VERSION}
        )

        find_program(MACDEPLOYQT_EXECUTABLE macdeployqt HINTS "${QT6_INSTALL_PREFIX}/bin" "${Qt6_DIR}/../../../bin")
        if(MACDEPLOYQT_EXECUTABLE)
            add_custom_command(TARGET ${PROJECT_NAME}_gui POST_BUILD
                COMMAND "${MACDEPLOYQT_EXECUTABLE}" "$<TARGET_BUNDLE_DIR:${PROJECT_NAME}_gui>" -always-overwrite
            )
        endif()
    endif()

    # Shipped with the window version, next to LICENSE and licenses/LGPL-3.0.txt.
    configure_file(licenses/Qt-NOTICE.txt.in "${CMAKE_BINARY_DIR}/Qt-NOTICE.txt" @ONLY)

    message(STATUS "pt2reaper_gui: building with Qt ${Qt6_VERSION}")
elseif(PT2REAPER_GUI)
    message(STATUS "pt2reaper_gui: Qt 6 not found, building the console program only (set CMAKE_PREFIX_PATH to Qt)")
endif()
