cmake_minimum_required(VERSION 3.16)
project(ReflexArena LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

# OpenCV: core, imgproc, highgui, videoio, dnn lazımdır; freetype (contrib) varsa
# Azərbaycan hərfləri düzgün göstərilir, yoxdursa sadə şriftə keçilir.
# Ubuntu-nun OpenCV 4.6-sı RTMPose modelini aça bilmir (ONNX Clip), 4.10 ilə yoxlanılıb.
# /usr/local-dakı özün yığdığın versiya üstün tutulur.
if(POLICY CMP0146)
  cmake_policy(SET CMP0146 OLD)  # CUDA ilə yığılmış OpenCV konfiqurasiyası FindCUDA istifadə edir
endif()
find_package(OpenCV 4.8 REQUIRED HINTS /usr/local/lib/cmake/opencv4)
set(RA_OPENCV_LIBS opencv_core opencv_imgproc opencv_highgui opencv_videoio opencv_dnn)
if(TARGET opencv_freetype)
  list(APPEND RA_OPENCV_LIBS opencv_freetype)
  set(RA_HAVE_FREETYPE ON)
endif()
message(STATUS "OpenCV ${OpenCV_VERSION}, freetype: ${RA_HAVE_FREETYPE}")

add_executable(reflex_arena
  src/main.cpp
  src/pose.cpp
  src/ui.cpp
  src/games/reflex.cpp
  src/games/meteor.cpp
  src/games/slicer.cpp
  src/games/posematch.cpp
)
target_include_directories(reflex_arena PRIVATE src)
target_link_libraries(reflex_arena PRIVATE ${RA_OPENCV_LIBS})
target_compile_definitions(reflex_arena PRIVATE RA_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
if(RA_HAVE_FREETYPE)
  target_compile_definitions(reflex_arena PRIVATE RA_HAVE_FREETYPE=1)
endif()
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
  target_compile_options(reflex_arena PRIVATE -Wall -Wextra)
endif()
