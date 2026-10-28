#pragma once
#include "MotionScene.hpp"
#include <whb/gfx.h>
#include <gx2r/buffer.h>
#include <vector>

namespace motiontest {
/**
 * @brief Send colored triangles to the Wii U GX2 graphics hardware.
 */
class GpuRenderer {
public:

    /**
     * @brief Load the embedded graphics shader and make space for the vertices.
     */
    bool initialize();

    /**
     * @brief Draw the same scene on the TV and the GamePad.
     */
    void present(const std::vector<GPUVertex>& vertices);

    /**
     * @brief Free the GPU resources before the application exits.
     */
    void shutdown();
private:
    /** @brief Set aside space for at most 65,536 vertices to avoid creating new GPU buffers every frame. */
    static constexpr unsigned MaxVertices = 65536;
    WHBGfxShaderGroup shader_{};
    GX2RBuffer vertices_{};

    unsigned count_=0;
    bool ready_=false;

    /**
     * @brief Issue the actual GPU draw command for one screen.
     */
    void draw();
};
}
