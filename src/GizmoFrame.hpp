#pragma once
#include "MotionOrientation.hpp"
#include <cmath>

namespace motiontest {

/**
 * @brief Match the gizmo’s calibrated forward direction to the camera’s forward direction.
 * X means camera right, Y means camera up, and Z means camera forward.
 * The yaw and pitch here are captured once when calibration completes, instead of following every later camera movement.
 */
inline SensorVector alignWithCalibratedCamera(SensorVector direction,
                                              float cameraYaw,float cameraPitch){
    const float cy=std::cos(cameraYaw),sy=std::sin(cameraYaw);
    const float cp=std::cos(cameraPitch),sp=std::sin(cameraPitch);
    return {direction.x*cy-direction.y*sy*sp+direction.z*sy*cp,
            direction.y*cp+direction.z*sp,
            -direction.x*sy-direction.y*cy*sp+direction.z*cy*cp};
}
}
