cmake_minimum_required(VERSION 3.25)
project(alt-trans VERSION 0.2.5 LANGUAGES CXX)
if(MSVC)
    add_compile_options(/utf-8)
endif()

include(GNUInstallDirs)
set(ALTRANS_CT2_SOURCE_DIR "" CACHE PATH "CTranslate2 source with CPU submodules (see packaging/build-rpm.sh)")

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_AUTOMOC OFF)
set(CMAKE_AUTORCC OFF)
set(CMAKE_AUTOUIC OFF)

option(ALTRANS_BUILD_APP "Build the Qt desktop application when Qt 6 is available" ON)

add_library(alttrans-core STATIC
    src/core/text_layout.cpp
)
target_include_directories(alttrans-core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)

add_executable(alt-trans-core-smoke tests/core_smoke.cpp)
target_link_libraries(alt-trans-core-smoke PRIVATE alttrans-core)

if(ALTRANS_BUILD_APP)
    set(qt_components Core Gui Qml Quick Network)
    if(WIN32)
        set(hotkey_source src/app/hotkeyservice_win.cpp)
        set(platform_library user32)
    else()
        list(APPEND qt_components DBus)
        set(hotkey_source src/app/hotkeyservice.cpp)
        set(platform_library Qt6::DBus)
    endif()
    find_package(Qt6 6.5 REQUIRED COMPONENTS ${qt_components})
    if(Qt6_FOUND)
        set(CMAKE_AUTOMOC ON)
        set(CMAKE_AUTORCC ON)
        set(CMAKE_AUTOUIC ON)
        qt_add_executable(alt-trans
            src/main.cpp
            src/app/appcontroller.cpp
            src/app/appcontroller.h
            src/app/configstore.cpp
            src/app/configstore.h
            ${hotkey_source}
            src/app/hotkeyservice.h
            src/app/localtextworker.cpp
            src/app/localtextworker.h
            src/app/screencapture.cpp
            src/app/screencapture.h
            src/app/translationservice.cpp
            src/app/translationservice.h
            qml/qml.qrc
        )
        if(WIN32)
            find_package(Tesseract CONFIG REQUIRED)
            find_package(Leptonica CONFIG REQUIRED)
            find_package(absl CONFIG REQUIRED)
            find_package(protobuf CONFIG REQUIRED)
            find_path(SENTENCEPIECE_INCLUDE_DIR NAMES sentencepiece_processor.h REQUIRED)
            find_library(SENTENCEPIECE_LIBRARY NAMES sentencepiece REQUIRED)
            # A Debug import library here means the vcpkg triplet installed both
            # configurations, and CMake resolved the wrong one. Link errors are then
            # reported as LNK2038 (MDd_DynamicDebug) far from the cause.
            if(SENTENCEPIECE_LIBRARY MATCHES "[/\\\\]debug[/\\\\]")
                message(FATAL_ERROR
                    "Found the Debug SentencePiece library (${SENTENCEPIECE_LIBRARY}). "
                    "Configure with -DVCPKG_TARGET_TRIPLET=x64-windows-release and "
                    "-DVCPKG_OVERLAY_TRIPLETS=<repo>/packaging/windows/triplets.")
            endif()
            message(STATUS "Using SentencePiece: ${SENTENCEPIECE_LIBRARY}")
            # vcpkg ships SentencePiece as a static library on Windows.
            set(engine_libraries Tesseract::libtesseract leptonica ${SENTENCEPIECE_LIBRARY}
                protobuf::libprotobuf-lite absl::strings absl::flags absl::flags_parse absl::log absl::check)
            set_target_properties(alt-trans PROPERTIES WIN32_EXECUTABLE TRUE)
        else()
            find_package(PkgConfig REQUIRED)
            pkg_check_modules(TESSERACT REQUIRED IMPORTED_TARGET tesseract lept)
            pkg_check_modules(SENTENCEPIECE REQUIRED IMPORTED_TARGET sentencepiece)
            set(engine_libraries PkgConfig::TESSERACT PkgConfig::SENTENCEPIECE)
        endif()
        if(NOT EXISTS "${ALTRANS_CT2_SOURCE_DIR}/CMakeLists.txt")
            message(FATAL_ERROR "Set ALTRANS_CT2_SOURCE_DIR to the pinned CTranslate2 source (see README.md)")
        endif()
        block()
            set(CMAKE_POLICY_VERSION_MINIMUM 3.5)
            set(CMAKE_POLICY_DEFAULT_CMP0077 NEW)
            set(CMAKE_POLICY_DEFAULT_CMP0126 NEW)
            set(WITH_MKL OFF)
            set(WITH_RUY ON)
            set(OPENMP_RUNTIME COMP)
            set(BUILD_CLI OFF)
            set(BUILD_SHARED_LIBS ${WIN32})
            if(NOT WIN32)
                set(BUILD_SHARED_LIBS OFF)
            endif()
            add_subdirectory("${ALTRANS_CT2_SOURCE_DIR}" "${CMAKE_CURRENT_BINARY_DIR}/ct2" EXCLUDE_FROM_ALL)
        endblock()
        add_executable(alt-trans-engine src/engine/main.cpp src/engine/models.cpp src/engine/ocr.cpp
            src/engine/inference.cpp models/catalog.qrc)
        target_link_libraries(alt-trans-engine PRIVATE Qt6::Core Qt6::Network ${engine_libraries} ctranslate2)
        if(WIN32)
            target_include_directories(alt-trans-engine PRIVATE "${SENTENCEPIECE_INCLUDE_DIR}")
            install(TARGETS ctranslate2 RUNTIME DESTINATION bin)
        endif()
        add_dependencies(alt-trans alt-trans-engine)
        add_executable(alt-trans-local-worker-smoke tests/local_text_worker_smoke.cpp src/app/localtextworker.cpp)
        target_include_directories(alt-trans-local-worker-smoke PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
        target_link_libraries(alt-trans-local-worker-smoke PRIVATE Qt6::Core)
        add_test(NAME alt-trans-local-worker-smoke COMMAND alt-trans-local-worker-smoke)
        target_include_directories(alt-trans PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
        target_link_libraries(alt-trans PRIVATE
            Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick Qt6::Network ${platform_library}
            alttrans-core
        )
        target_compile_definitions(alt-trans PRIVATE
            ALTRANS_VERSION="${PROJECT_VERSION}"
            ALTRANS_ENGINE_INSTALL_DIR="${CMAKE_INSTALL_FULL_LIBEXECDIR}/alt-trans"
        )
        install(TARGETS alt-trans RUNTIME DESTINATION bin)
        if(WIN32)
            install(TARGETS alt-trans-engine RUNTIME DESTINATION bin)
            # A clean Windows box has no MSVC runtime, so ship it next to the
            # executables: without it alt-trans.exe dies before showing a window.
            file(TO_CMAKE_PATH "$ENV{VCToolsRedistDir}" altrans_vc_redist_dir)
            if(altrans_vc_redist_dir AND EXISTS "${altrans_vc_redist_dir}/x64/Microsoft.VC143.CRT")
                file(GLOB altrans_vc_redist "${altrans_vc_redist_dir}/x64/Microsoft.VC143.CRT/*.dll")
                install(FILES ${altrans_vc_redist} DESTINATION bin)
            endif()
        else()
            install(FILES packaging/io.github.alttrans.desktop DESTINATION share/applications)
            install(FILES packaging/io.github.alttrans.metainfo.xml DESTINATION share/metainfo)
            install(TARGETS alt-trans-engine RUNTIME DESTINATION ${CMAKE_INSTALL_LIBEXECDIR}/alt-trans)
        endif()
        install(FILES "${ALTRANS_CT2_SOURCE_DIR}/LICENSE" DESTINATION share/licenses/alt-trans RENAME CTranslate2-LICENSE)
        foreach(dep IN ITEMS cpu_features spdlog ruy ruy/third_party/cpuinfo)
            string(REPLACE "/" "-" notice "${dep}")
            install(FILES "${ALTRANS_CT2_SOURCE_DIR}/third_party/${dep}/LICENSE" DESTINATION share/licenses/alt-trans RENAME "${notice}-LICENSE")
        endforeach()
        install(FILES models/README.md DESTINATION share/alt-trans/models)
        install(FILES packaging/io.github.alttrans.svg DESTINATION share/icons/hicolor/scalable/apps)
    else()
        message(STATUS "Qt 6 development files not found; building core smoke target only")
    endif()
endif()

enable_testing()
add_test(NAME alt-trans-core-smoke COMMAND alt-trans-core-smoke)
