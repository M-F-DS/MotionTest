#pragma once
#include <array>
#include <cstdint>
#include <vector>
#include "MotionTypes.hpp"
#include "MotionOrientation.hpp"

namespace motiontest {
constexpr int kWidth = 1280;
constexpr int kHeight = 720;

/**
 * @brief Describe one corner of a triangle sent to the GPU.
 * Clip coordinates describe where that corner appears on the screen, and color stores its red, green, blue, and alpha values.
 */
struct GPUVertex {
    float clip[4];
    float color[4];
};

/**
 * @brief Store the four values changed with the directional buttons.
 */
struct Settings {
    int lookSensitivity = 5;
    int lookAcceleration = 2;
    int gyroSensitivity = 5;
    int gyroSmoothing = 5;
};

/**
 * @brief Own the small first-person test world and its motion-aiming state.
 */
class Scene {
public:

    /**
     * @brief Generate five cubes in fixed world positions when the app starts.
     */
    Scene();

    /**
     * @brief Move the camera and update settings and motion aiming for one frame.
     */
    void update(const Controls& controls, float deltaSeconds);

    /**
     * @brief Turn the visible world and the interface into colored GPU triangles.
     */
    void buildGpuScene(std::vector<GPUVertex>& triangles) const;

    /**
     * @brief Give read-only access to the current sensitivity settings.
     */
    const Settings& settings() const { return settings_; }

    /**
     * @brief Find the setting highlighted by the directional buttons.
     */
    int selectedSetting() const { return selectedSettingIndex_; }

    /**
     * @brief Say whether a recent motion sensor sample has arrived.
     */
    bool motionActive() const { return motionActive_; }

    /**
     * @brief Return the camera’s horizontal direction in radians.
     */
    float cameraYaw() const { return cameraYawRadians_; }

    /**
     * @brief Return the camera’s vertical direction in radians.
     */
    float cameraPitch() const { return cameraPitchRadians_; }

    /**
     * @brief Return the camera’s horizontal direction at the end of calibration.
     */
    float gizmoAnchorYaw() const { return gizmoAnchorYaw_; }

    /**
     * @brief Return the camera’s vertical direction at the end of calibration.
     */
    float gizmoAnchorPitch() const { return gizmoAnchorPitch_; }

    /**
     * @brief Say whether the gizmo already remembers a calibration direction.
     */
    bool hasGizmoAnchor() const { return gizmoAnchorSet_; }
private:
    struct Cube { float x, z, sx, sy, sz; };
    std::array<Cube, 5> targetCubes_{};
    Settings settings_{};
    int selectedSettingIndex_ = 0;
    float cameraPositionX_ = 0.0f, cameraPositionZ_ = 0.0f, cameraYawRadians_ = 0.0f, cameraPitchRadians_ = 0.0f;
    MotionOrientation orientation_{};
    float gizmoAnchorYaw_=0.f, gizmoAnchorPitch_=0.f;
    bool gizmoAnchorSet_=false;
    float smoothedYawRate_ = 0.0f, smoothedPitchRate_ = 0.0f;
    float latestYawRate_ = 0.0f, latestPitchRate_ = 0.0f;
    int previousControllerChannel_ = -9;
    uint8_t previousControllerType_ = 0;
    float previousDs3TiltRadians_ = 0.0f;
    bool ds3TiltInitialized_ = false;
    float yawBiasRadiansPerSecond_=0.f,pitchBiasRadiansPerSecond_=0.f,rollBiasRadiansPerSecond_=0.f;
    float stationarySeconds_=0.f;
    float previousAccel_[3]{};
    bool previousAccelKnown_=false,biasReady_=false;
    bool motionActive_ = false;
    float secondsSinceMotionSample_ = 1.0f;

    /**
     * @brief Clear motion smoothing and show the calibration countdown again.
     */
    void resetMotion();
    /**
     * @brief Move the selected setting and change its value when the D-pad is pressed.
     */
    void updateSettings(const Controls& input);
    /**
     * @brief Turn sensor measurements into camera yaw and pitch rates.
     * This is gameplay-specific aiming, which is separate from the physical controller orientation used by the gizmo.
     */
    void updateMotionAiming(const MotionSample& motionSample, float deltaSeconds);
};
}
