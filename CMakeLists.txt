cmake_minimum_required(VERSION 3.13)
project(GCafeMotionTest LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Compile the Wii U code with C++17 and include the shader binary that is already embedded in the generated folder.
# A separate shader compiler is not needed during this build.
add_executable(GCafeMotionTest
    src/main.cpp
    src/ControllerInput.cpp
    src/MotionScene.cpp
    src/SceneRender.cpp
    src/MotionOrientation.cpp
    src/GpuRenderer.cpp
)
target_include_directories(GCafeMotionTest PRIVATE src generated)
wut_create_rpx(GCafeMotionTest)
