cmake_minimum_required(VERSION 3.25)

project(HPB
    VERSION 0.1.0
    DESCRIPTION "HPB - Hairy Palantir Balls - privacy camera that blurs faces in real time"
    LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Qt tooling: moc for Q_OBJECT, rcc for .qrc resources.
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC OFF)

# Put binaries in one place so windeployqt + run is simple.
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")

# --- Dependencies -----------------------------------------------------------
# See README.md for how the prebuilt SDKs are obtained (tools/get-deps.ps1, tools/get-opencv.ps1).
find_package(Qt6 6.5 REQUIRED COMPONENTS Core Gui Widgets OpenGL OpenGLWidgets)

# OpenCV: capture (CAP_MSMF), and dnn/YuNet in later slices.
if(NOT DEFINED OpenCV_DIR)
    set(OpenCV_DIR "C:/opencv/opencv/build" CACHE PATH "OpenCV build directory")
endif()
find_package(OpenCV REQUIRED)

# ONNX Runtime (DirectML) prebuilt SDK — see tools/get-onnx.ps1.
if(NOT DEFINED ONNXRUNTIME_DIR)
    set(ONNXRUNTIME_DIR "C:/onnxruntime-directml" CACHE PATH "ONNX Runtime DirectML SDK")
endif()

# --- Target -----------------------------------------------------------------
add_executable(HPB WIN32
    src/main.cpp

    src/app/FramelessWindow.h
    src/app/FramelessWindow.cpp
    src/app/TitleBar.h
    src/app/TitleBar.cpp
    src/app/SideBar.h
    src/app/SideBar.cpp
    src/app/MainWindow.h
    src/app/MainWindow.cpp
    src/app/AppController.h
    src/app/AppController.cpp
    src/app/Pipeline.h
    src/app/Pipeline.cpp

    src/widgets/VideoView.h
    src/widgets/VideoView.cpp
    src/widgets/DetectionOverlay.h
    src/widgets/DetectionOverlay.cpp
    src/widgets/Toast.h
    src/widgets/Toast.cpp
    src/widgets/ToggleSwitch.h
    src/widgets/ToggleSwitch.cpp

    src/core/FrameSource.h
    src/core/Clock.h
    src/core/Detection.h
    src/core/FramePacket.h
    src/core/BlurParams.h
    src/core/BoundedQueue.h
    src/core/InferenceBackend.h
    src/core/FaceDetector.h
    src/core/FaceDetector.cpp
    src/core/OrtYuNet.h
    src/core/OrtYuNet.cpp
    src/core/FaceTracker.h
    src/core/FaceTracker.cpp
    src/core/FaceRecognizer.h
    src/core/FaceRecognizer.cpp
    src/core/UserBank.h
    src/core/UserBank.cpp
    src/core/CameraFrameSource.h
    src/core/CameraFrameSource.cpp
    src/core/VideoFileFrameSource.h
    src/core/VideoFileFrameSource.cpp
    src/core/CameraEnumerator.h
    src/core/CameraEnumerator.cpp

    src/pages/Page.h
    src/pages/Page.cpp
    src/pages/LivePage.h
    src/pages/LivePage.cpp
    src/pages/DevicesPage.h
    src/pages/DevicesPage.cpp
    src/pages/BlurPage.h
    src/pages/BlurPage.cpp
    src/pages/PerformancePage.h
    src/pages/PerformancePage.cpp
    src/pages/PeoplePage.h
    src/pages/PeoplePage.cpp
    src/pages/PersonGalleryDialog.h
    src/pages/PersonGalleryDialog.cpp
    src/pages/AboutPage.h
    src/pages/AboutPage.cpp

    resources/app.qrc
)

target_include_directories(HPB PRIVATE src ${OpenCV_INCLUDE_DIRS} "${ONNXRUNTIME_DIR}/include")

target_compile_definitions(HPB PRIVATE
    HPB_VERSION="${PROJECT_VERSION}"
    UNICODE _UNICODE
    WIN32_LEAN_AND_MEAN NOMINMAX)

target_link_libraries(HPB PRIVATE
    Qt6::Core
    Qt6::Gui
    Qt6::Widgets
    Qt6::OpenGL
    Qt6::OpenGLWidgets
    ${OpenCV_LIBS}
    "${ONNXRUNTIME_DIR}/lib/onnxruntime.lib"
    dwmapi          # DwmExtendFrameIntoClientArea (custom frameless shadow)
    user32
    # Media Foundation: camera enumeration with friendly names + native formats
    mf mfplat mfreadwrite mfuuid ole32)

if(MSVC)
    target_compile_options(HPB PRIVATE /W4 /permissive- /utf-8 /EHsc)
endif()

# --- Deploy Qt runtime next to the exe so it runs from the build tree --------
# windeployqt lives in the Qt bin dir alongside qmake.
get_target_property(_qmake_exe Qt6::qmake IMPORTED_LOCATION)
get_filename_component(_qt_bin_dir "${_qmake_exe}" DIRECTORY)
find_program(WINDEPLOYQT_EXECUTABLE windeployqt HINTS "${_qt_bin_dir}")

if(WINDEPLOYQT_EXECUTABLE)
    add_custom_command(TARGET HPB POST_BUILD
        COMMAND "${WINDEPLOYQT_EXECUTABLE}"
                --no-translations
                --no-system-d3d-compiler
                --no-opengl-sw
                "$<TARGET_FILE:HPB>"
        COMMENT "Deploying Qt runtime next to HPB.exe"
        VERBATIM)
endif()

# Copy OpenCV runtime DLLs (world + ffmpeg) next to the exe.
file(GLOB OPENCV_RUNTIME_DLLS
    "${OpenCV_DIR}/x64/*/bin/opencv_world*.dll"
    "${OpenCV_DIR}/x64/*/bin/opencv_videoio_ffmpeg*.dll")
if(OPENCV_RUNTIME_DLLS)
    add_custom_command(TARGET HPB POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
                ${OPENCV_RUNTIME_DLLS} "$<TARGET_FILE_DIR:HPB>"
        COMMENT "Copying OpenCV runtime DLLs next to HPB.exe"
        VERBATIM)
endif()

# Copy ONNX Runtime + DirectML runtime DLLs next to the exe.
file(GLOB ONNXRUNTIME_DLLS "${ONNXRUNTIME_DIR}/bin/*.dll")
if(ONNXRUNTIME_DLLS)
    add_custom_command(TARGET HPB POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
                ${ONNXRUNTIME_DLLS} "$<TARGET_FILE_DIR:HPB>"
        COMMENT "Copying ONNX Runtime / DirectML DLLs next to HPB.exe"
        VERBATIM)
endif()

# Copy ML models (YuNet .onnx) into <exe>/models so they load at runtime.
add_custom_command(TARGET HPB POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
            "${CMAKE_SOURCE_DIR}/models" "$<TARGET_FILE_DIR:HPB>/models"
    COMMENT "Copying ML models next to HPB.exe"
    VERBATIM)
