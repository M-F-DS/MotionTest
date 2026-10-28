#pragma once
#include "MotionTypes.hpp"

namespace motiontest {

/**
 * @brief Represent a 3D direction with X, Y, and Z components.
 */
struct SensorVector {float x=0.f,y=0.f,z=0.f;};

/**
 * @brief Estimate how the controller is rotated from gyroscope and accelerometer data.
 * A gyroscope measures turning speed, so we add many tiny rotations together to estimate an angle.
 * An accelerometer can give a rough vertical direction because it feels gravity, but it cannot tell us which way is north.
 * A quaternion is a four-number way to store 3D rotation without the awkward edge cases of three separate angles.
 */
class MotionOrientation {
public:

    /**
     * @brief Forget the old reference and start a new three-second calibration.
     */
    void reset();

    /**
     * @brief Accept the newest sensor measurement and update the orientation estimate.
     * @param sample The current sensor measurement.
     * @param deltaSeconds Time since the last picture was drawn, measured in seconds.
     */
    void update(const MotionSample& sample,float deltaSeconds);

    /**
     * @brief Rotate a direction fixed to the controller so it can be drawn in the world.
     * @param local A direction measured in the controller’s own X, Y, and Z axes.
     * @return The same direction after applying the estimated controller rotation.
     */
    SensorVector rotate(SensorVector local) const;

    /**
     * @brief Return the latest bias-corrected gyro rates, in radians per second.
     */
    SensorVector angularVelocity() const {return rate_;}

    /**
     * @brief Return the latest acceleration, in units of g.
     */
    SensorVector acceleration() const {return accel_;}

    /**
     * @brief Return seconds left on the three-second calibration countdown.
     */
    float remaining() const {return calibrationSecondsRemaining_;}

    /**
     * @brief Tell the rest of the app whether the calibration succeeded.
     */
    bool calibrated() const {return calibrated_;}

    /**
     * @brief Tell the rest of the app whether recent motion data is usable.
     */
    bool available() const {return available_;}
private:
    struct Quaternion {float w=1.f,x=0.f,y=0.f,z=0.f;};
    Quaternion orientation_{};
    SensorVector rate_{}, accel_{}, gyroBias_{}, calibrationRateSum_{}, restingAcceleration_{};
    float calibrationSecondsRemaining_=3.f, stationarySeconds_=0.f, calibrationSamplesSeconds_=0.f, age_=1.f;
    bool calibrated_=false,available_=false,previousAccelerationKnown_=false;
    SensorVector previousAcceleration_{};
};
}
