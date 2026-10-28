#include "MotionOrientation.hpp"

#include <algorithm>
#include <cmath>

namespace motiontest {
namespace {
constexpr float kRadiansPerDegree = 3.14159265358979323846f / 180.f;
constexpr float kCalibrationDurationSeconds = 3.f;
constexpr float kMaximumSampleIntervalSeconds = 0.1f;
constexpr float kSensorTimeoutSeconds = 0.12f;
constexpr float kGyroDeadzoneRadiansPerSecond = 0.008f;

/** @brief Add two 3D vectors one component at a time. */
SensorVector add(SensorVector first, SensorVector second) {
    return {first.x + second.x, first.y + second.y, first.z + second.z};
}

/** @brief Subtract two vectors to find the difference between their directions. */
SensorVector subtract(SensorVector first, SensorVector second) {
    return {first.x - second.x, first.y - second.y, first.z - second.z};
}

/** @brief Multiply all three parts of a vector by the same number. */
SensorVector scale(SensorVector vector, float amount) {
    return {vector.x * amount, vector.y * amount, vector.z * amount};
}

/** @brief Find the length of a 3D vector with the Pythagorean theorem. */
float length(SensorVector vector) {
    return std::sqrt(vector.x * vector.x + vector.y * vector.y + vector.z * vector.z);
}

/**
 * @brief Find a direction perpendicular to two other directions.
 * The cross product helps calculate the small correction that keeps the orientation aligned with gravity.
 */
SensorVector cross(SensorVector first, SensorVector second) {
    return {
        first.y * second.z - first.z * second.y,
        first.z * second.x - first.x * second.z,
        first.x * second.y - first.y * second.x
    };
}

/**
 * @brief Convert supported gyro axes into radians per second.
 * The GamePad already supplies this unit, while Bloopair uses 16 integer counts per degree per second.
 * The mask prevents missing DS3 axes from being mistaken for actual sensor readings.
 */
SensorVector gyroInRadians(const MotionSample& sample) {
    if (sample.gamepad) {
        return {sample.bodyGyro[0], sample.bodyGyro[1], sample.bodyGyro[2]};
    }
    const float conversion = kRadiansPerDegree / kGyroCountsPerDegreePerSecond;
    return {
        (sample.gyroAxes & 0x01) ? sample.gyro[0] * conversion : 0.f,
        (sample.gyroAxes & 0x02) ? sample.gyro[1] * conversion : 0.f,
        (sample.gyroAxes & 0x04) ? sample.gyro[2] * conversion : 0.f
    };
}

/**
 * @brief Convert the accelerometer reading into units of g.
 * The value 8192 corresponds to one g, so dividing by 8192 produces a value near -1 on the Y axis of a controller resting face-up.
 */
SensorVector accelerationInG(const MotionSample& sample) {
    if (sample.accelAxes != 0x07) return {};
    return {
        sample.accel[0] / kAccelerationCountsPerG,
        sample.accel[1] / kAccelerationCountsPerG,
        sample.accel[2] / kAccelerationCountsPerG
    };
}

/**
 * @brief Rotate a direction using a quaternion.
 * A quaternion stores one complete 3D rotation in four numbers so that turning around several axes does not make the axes lock together.
 */
SensorVector rotateByQuaternion(float w, float x, float y, float z, SensorVector direction) {
    const SensorVector rotationAxis{x, y, z};
    const SensorVector twiceCross = scale(cross(rotationAxis, direction), 2.f);
    return add(direction, add(scale(twiceCross, w), cross(rotationAxis, twiceCross)));
}

/**
 * @brief Remove a tiny remaining gyro rate so that the controller does not drift while resting.
 * The deadzone is about half a degree per second, expressed in radians per second.
 */
float removeDeadzone(float rate) {
    return std::copysign(std::max(0.f, std::fabs(rate) - kGyroDeadzoneRadiansPerSecond), rate);
}
}

/** @brief Start a fresh three-second calibration and clear the previous estimated orientation. */
void MotionOrientation::reset() {
    orientation_ = {};
    rate_ = {};
    accel_ = {};
    gyroBias_ = {};
    calibrationRateSum_ = {};
    restingAcceleration_ = {};
    previousAcceleration_ = {};
    calibrationSecondsRemaining_ = kCalibrationDurationSeconds;
    stationarySeconds_ = 0.f;
    calibrationSamplesSeconds_ = 0.f;
    age_ = 1.f;
    calibrated_ = false;
    available_ = false;
    previousAccelerationKnown_ = false;
}

/**
 * @brief Use new sensor samples to calibrate, estimate rotation, and reduce resting drift.
 * @param sample The latest controller motion report, which may contain only some axes.
 * @param deltaSeconds The time since the previous frame, measured in seconds.
 */
void MotionOrientation::update(const MotionSample& sample, float deltaSeconds) {
    deltaSeconds = std::clamp(deltaSeconds, 0.001f, kMaximumSampleIntervalSeconds);
    age_ += deltaSeconds;

    if (!sample.connected) {
        available_ = false;
        rate_ = {};
        return;
    }
    if (!sample.newSample) {
        if (age_ > kSensorTimeoutSeconds) {
            available_ = false;
            rate_ = {};
        }
        return;
    }

    const float sampleSeconds = std::clamp(age_, 0.001f, kMaximumSampleIntervalSeconds);
    age_ = 0.f;
    const SensorVector rawGyro = gyroInRadians(sample);
    accel_ = accelerationInG(sample);
    available_ = sample.gamepad || (sample.gyroAxes & 0x07) == 0x07 || sample.accelAxes == 0x07;

    const float accelerationMagnitude = length(accel_);
    const float accelerationChange = previousAccelerationKnown_
        ? length(subtract(accel_, previousAcceleration_)) : 0.f;
    previousAcceleration_ = accel_;
    previousAccelerationKnown_ = sample.accelAxes == 0x07;

    // The sensor should measure around one g while resting, with very small changes in acceleration and gyro speed.
    // The 0.80 to 1.20 g interval allows a little sensor error without accepting strong acceleration as a resting state.
    const bool stationary = accelerationMagnitude > 0.80f && accelerationMagnitude < 1.20f &&
                            accelerationChange < 0.035f && length(rawGyro) < 0.16f;

    if (!calibrated_) {
        if (!stationary) {
            calibrationSecondsRemaining_ = kCalibrationDurationSeconds;
            calibrationRateSum_ = {};
            calibrationSamplesSeconds_ = 0.f;
            return;
        }
        calibrationSecondsRemaining_ = std::max(0.f, calibrationSecondsRemaining_ - sampleSeconds);
        calibrationRateSum_ = add(calibrationRateSum_, scale(rawGyro, sampleSeconds));
        calibrationSamplesSeconds_ += sampleSeconds;

        // The timer should finish only after enough fresh, stable sensor data has been collected.
        if (calibrationSecondsRemaining_ <= 0.f && calibrationSamplesSeconds_ > 2.f) {
            gyroBias_ = scale(calibrationRateSum_, 1.f / calibrationSamplesSeconds_);
            restingAcceleration_ = accel_;
            orientation_ = {};
            calibrated_ = true;
            rate_ = {};
            stationarySeconds_ = 0.f;
        }
        return;
    }

    if (stationary) {
        stationarySeconds_ += sampleSeconds;
        if (stationarySeconds_ > 0.35f) {
            // A very slow correction can compensate for a sensor warming up without constantly redefining its zero point.
            const float blend = 1.f - std::exp(-0.20f * sampleSeconds);
            gyroBias_ = add(gyroBias_, scale(subtract(rawGyro, gyroBias_), blend));
        }
    } else {
        stationarySeconds_ = 0.f;
    }

    const SensorVector withoutBias = subtract(rawGyro, gyroBias_);
    rate_ = {removeDeadzone(withoutBias.x), removeDeadzone(withoutBias.y), removeDeadzone(withoutBias.z)};
    SensorVector rateToIntegrate = rate_;

    // Gravity points toward the ground, so the measured acceleration can correct the estimated tilt when the controller is not moving.
    // Gravity cannot tell which way the controller faces around the vertical axis, so this does not intentionally reset yaw.
    const bool gravityIsStable = stationarySeconds_ > 0.50f &&
                                 accelerationMagnitude > 0.94f && accelerationMagnitude < 1.06f &&
                                 accelerationChange < 0.018f && length(rate_) < 0.05f &&
                                 length(restingAcceleration_) > 0.5f;
    if (gravityIsStable) {
        const SensorVector expectedGravity = rotateByQuaternion(
            orientation_.w, -orientation_.x, -orientation_.y, -orientation_.z, restingAcceleration_);
        const SensorVector tiltCorrection = cross(accel_, expectedGravity);
        rateToIntegrate = add(rateToIntegrate, scale(tiltCorrection, 0.7f));
    }

    // The quaternion rotation equation includes a factor of one half because angular velocity rotates a direction by half its angle in quaternion space.
    // After adding the tiny rotation for this sample, normalization restores the quaternion's length to one.
    const float halfSampleSeconds = 0.5f * sampleSeconds;
    const Quaternion previous = orientation_;
    orientation_.w += halfSampleSeconds * (-previous.x * rateToIntegrate.x - previous.y * rateToIntegrate.y - previous.z * rateToIntegrate.z);
    orientation_.x += halfSampleSeconds * (previous.w * rateToIntegrate.x + previous.y * rateToIntegrate.z - previous.z * rateToIntegrate.y);
    orientation_.y += halfSampleSeconds * (previous.w * rateToIntegrate.y + previous.z * rateToIntegrate.x - previous.x * rateToIntegrate.z);
    orientation_.z += halfSampleSeconds * (previous.w * rateToIntegrate.z + previous.x * rateToIntegrate.y - previous.y * rateToIntegrate.x);

    const float quaternionLength = std::sqrt(orientation_.w * orientation_.w +
                                             orientation_.x * orientation_.x +
                                             orientation_.y * orientation_.y +
                                             orientation_.z * orientation_.z);
    if (quaternionLength > 0.0001f) {
        orientation_.w /= quaternionLength;
        orientation_.x /= quaternionLength;
        orientation_.y /= quaternionLength;
        orientation_.z /= quaternionLength;
    }
}

/**
 * @brief Apply the estimated controller rotation to an arrow or direction.
 * @param local A direction expressed in the controller's local X, Y, and Z coordinates.
 * @return The direction after applying the controller rotation relative to calibration.
 */
SensorVector MotionOrientation::rotate(SensorVector local) const {
    return rotateByQuaternion(orientation_.w, orientation_.x, orientation_.y, orientation_.z, local);
}
}
