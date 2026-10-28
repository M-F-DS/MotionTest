#pragma once
#include <cstdint>

/**
 * @brief Define the small pieces of data shared by the input, physics, and graphics code.
 */
namespace motiontest {
/**
 * @brief Describe how the motion sensor numbers are stored.
 * Bloopair stores 16 integer steps for each degree per second of rotation.
 * An accelerometer reading of 8192 means about one g, which is the apparent force measured while a controller rests on a table.
 * One revolution is 2 pi radians, and VPAD uses revolutions per second for angular velocity.
 */
constexpr float kGyroCountsPerDegreePerSecond = 16.f;
constexpr float kAccelerationCountsPerG = 8192.f;
constexpr float kRadiansPerRevolution = 6.283185307179586f;


/**
 * @brief Hold one snapshot of a controller’s gyroscope and accelerometer.
 * The first array element is X, the second is Y, and the third is Z.
 * The axis bitmasks tell us which measurements really exist, because a DS3 has only one gyro axis.
 * A sequence number changes when Bloopair receives a new report, so we avoid treating the same measurement as new data.
 */
struct MotionSample {
    int16_t gyro[3]{};
    int16_t accel[3]{};
    uint16_t sequence = 0;

    uint8_t gyroAxes = 0;
    uint8_t accelAxes = 0;
    uint8_t controllerType = 0;
    bool gamepad = false;
    float bodyGyro[3]{};
    float yawRadiansPerSecond = 0.f;
    float pitchRadiansPerSecond = 0.f;
    float rollRadiansPerSecond = 0.f;
    bool connected = false;
    bool newSample = false;
};

/**
 * @brief Keep the buttons and sticks for the controller currently controlling the scene.
 * A channel of -1 means the Wii U GamePad, while 0 through 3 are wireless controller slots.
 * The calibration button starts a fresh stillness countdown without changing the player’s position.
 */
struct Controls {
    float leftX = 0, leftY = 0, rightX = 0, rightY = 0;
    bool up = false, down = false, left = false, right = false;
    bool calibrate = false;

    int selectedChannel = -1;
    MotionSample motion{};
};

}
