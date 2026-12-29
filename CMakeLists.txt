cmake_minimum_required(VERSION 3.22)
project(quantum_wing CXX C)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

set(CORE_SOURCES
  src/core/body.cpp
  src/game/tracking.cpp
  src/game/pilot.cpp
  src/game/demo.cpp
  src/game/space.cpp
  src/ui/strings.cpp
)
set(ENGINE_SOURCES
  ${CORE_SOURCES}
  src/app.cpp
  src/app_draw.cpp
  src/audio/audio.cpp
  src/gfx/gfx.cpp
  src/render/meshes.cpp
  src/render/renderer.cpp
  src/ui/shaping.cpp
  src/ui/ui.cpp
)

if(ANDROID)
  # Built by Gradle (android/app/build.gradle.kts) for each ABI.
  add_library(native_app_glue STATIC ${ANDROID_NDK}/sources/android/native_app_glue/android_native_app_glue.c)
  target_include_directories(native_app_glue PUBLIC ${ANDROID_NDK}/sources/android/native_app_glue)
  add_library(wing SHARED ${ENGINE_SOURCES} platform/android/android_main.cpp platform/android/camera_bridge.cpp)
  target_compile_options(wing PRIVATE -O3 -ffast-math -fno-exceptions -Wall)
  target_link_options(wing PRIVATE "-u" "ANativeActivity_onCreate" "-Wl,-z,max-page-size=16384")
  target_link_libraries(wing native_app_glue android log EGL GLESv3 aaudio m)
else()
  find_package(Threads REQUIRED)
  find_package(SDL2 QUIET)
  find_library(GLES_LIB GLESv2)
  if(SDL2_FOUND AND GLES_LIB)
    add_executable(wing_desktop ${ENGINE_SOURCES} platform/desktop/desktop_main.cpp)
    target_include_directories(wing_desktop PRIVATE ${SDL2_INCLUDE_DIRS})
    target_link_libraries(wing_desktop ${SDL2_LIBRARIES} ${GLES_LIB} Threads::Threads)
    target_compile_options(wing_desktop PRIVATE -O2 -Wall)
  endif()
  # The Windows and Linux game: SDL3, OpenGL 3.3 and ONNX Runtime for the tracker.
  # cmake -DNS_PC=ON -DCMAKE_PREFIX_PATH=<SDL3> -DONNXRUNTIME_DIR=<onnxruntime>
  option(NS_PC "Build the Windows / Linux game (quantum-wing)" OFF)
  if(NS_PC)
    find_package(SDL3 REQUIRED CONFIG)
    set(ONNXRUNTIME_DIR "" CACHE PATH "Folder of an ONNX Runtime release (include/ and lib/)")
    find_path(ORT_INCLUDE onnxruntime_cxx_api.h PATHS ${ONNXRUNTIME_DIR}/include ${ONNXRUNTIME_DIR}/include/onnxruntime NO_DEFAULT_PATH)
    find_library(ORT_LIB onnxruntime PATHS ${ONNXRUNTIME_DIR}/lib NO_DEFAULT_PATH)
    if(NOT ORT_INCLUDE OR NOT ORT_LIB)
      message(FATAL_ERROR "ONNX Runtime not found; set ONNXRUNTIME_DIR")
    endif()
    set(PC_SOURCES ${ENGINE_SOURCES} platform/pc/pc_main.cpp platform/pc/tracker.cpp third_party/glad/src/gl.c)
    if(WIN32)
      list(APPEND PC_SOURCES platform/pc/windows/quantum-wing.rc)
    endif()
    add_executable(quantum-wing ${PC_SOURCES})
    target_compile_definitions(quantum-wing PRIVATE NS_DESKTOP_GL)
    target_include_directories(quantum-wing PRIVATE third_party/glad/include ${ORT_INCLUDE})
    target_link_libraries(quantum-wing SDL3::SDL3 ${ORT_LIB} Threads::Threads)
    if(WIN32)
      set_target_properties(quantum-wing PROPERTIES WIN32_EXECUTABLE ON OUTPUT_NAME QuantumWing)
      target_compile_definitions(quantum-wing PRIVATE _USE_MATH_DEFINES NOMINMAX)
      if(MSVC)
        target_compile_options(quantum-wing PRIVATE /O2 /utf-8)
      endif()
    else()
      target_compile_options(quantum-wing PRIVATE -O2 -Wall)
      # libraries next to the game, in lib/
      set_target_properties(quantum-wing PROPERTIES BUILD_RPATH "\$ORIGIN/lib;${ONNXRUNTIME_DIR}/lib" INSTALL_RPATH "\$ORIGIN/lib")
    endif()
  endif()
  add_executable(test_core tests/test_core.cpp ${CORE_SOURCES})
  enable_testing()
  add_test(NAME core COMMAND test_core)
endif()
