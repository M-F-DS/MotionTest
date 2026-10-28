#include "MotionScene.hpp"
#include "ControllerInput.hpp"
#include "GpuRenderer.hpp"

#include <coreinit/thread.h>
#include <coreinit/time.h>
#include <proc_ui/procui.h>
#include <whb/gfx.h>
#include <whb/proc.h>

#include <algorithm>
#include <cstdint>
#include <vector>

namespace {
volatile bool exitRequested = false;
volatile bool homeMenuVisible = false;
volatile bool inputNeedsReconfigure = false;

/**
 * @brief Pause drawing and controller processing when the system HOME menu opens.
 */
uint32_t onHomeMenuOpen(void*){
    homeMenuVisible=true;
    return 0;
}

/**
 * @brief Resume the application and request fresh controller configuration after HOME closes.
 */
uint32_t onHomeMenuClose(void*){
    homeMenuVisible=false;
    inputNeedsReconfigure=true;
    return 0;
}

/**
 * @brief Stop the update loop when the console asks the app to exit.
 */
uint32_t onApplicationExit(void*){
    exitRequested=true;
    WHBProcStopRunning();
    return 0;
}
}

/**
 * @brief Start the Wii U application, update input and the test world, and draw each frame.
 * The HOME-menu message pump keeps running even while the game view is suspended.
 * When leaving the app, resources are shut down in the opposite order from setup.
 */
int main(int, char**){
    WHBProcInit();

    const bool graphicsInitialized = WHBGfxInit() == TRUE;
    motiontest::GpuRenderer renderer;
    bool rendererReady = false;
    if(graphicsInitialized){
        rendererReady=renderer.initialize();
    }

    // Priority 110 runs our pause and resume callbacks after the graphics library has handled its own foreground transitions.
    ProcUIRegisterCallback(PROCUI_CALLBACK_RELEASE,onHomeMenuOpen,nullptr,110);
    ProcUIRegisterCallback(PROCUI_CALLBACK_ACQUIRE,onHomeMenuClose,nullptr,110);
    ProcUIRegisterCallback(PROCUI_CALLBACK_EXIT,onApplicationExit,nullptr,110);

    motiontest::ControllerInput input;
    input.initialize();
    motiontest::Scene scene;
    std::vector<motiontest::GPUVertex> triangles;

    OSTime lastFrameTime = OSGetTime();
    while (!exitRequested && WHBProcIsRunning()) {

        if(homeMenuVisible||!ProcUIInForeground()){
            lastFrameTime = OSGetTime();
            OSSleepTicks(OSMillisecondsToTicks(16));
            continue;
        }
        if(inputNeedsReconfigure){
            inputNeedsReconfigure=false;
            input.reconfigure();
        }
        const OSTime now = OSGetTime();
        // The clock reports microseconds, but walking and angular velocity use seconds, so divide by one million.
        float deltaSeconds = float(OSTicksToMicroseconds(now - lastFrameTime)) / 1000000.f;
        lastFrameTime = now;
        deltaSeconds=std::max(.001f,std::min(.20f,deltaSeconds));
        scene.update(input.poll(deltaSeconds),deltaSeconds);
        if(rendererReady){
            scene.buildGpuScene(triangles);
            renderer.present(triangles);
        }else OSSleepTicks(OSMillisecondsToTicks(16));
    }
    input.shutdown();
    if(rendererReady)renderer.shutdown();
    if(graphicsInitialized)WHBGfxShutdown();
    WHBProcShutdown();
    return 0;
}
