#include "MotionScene.hpp"
#include <algorithm>
#include <cmath>

namespace motiontest {
namespace {
constexpr float pi = 3.14159265358979323846f;
constexpr float rad = pi / 180.f;

/**
 * @brief Keep a number between a chosen minimum and maximum.
 */
float clampFloat(float n,float lo,float hi){return std::max(lo,std::min(hi,n));}

/**
 * @brief Ignore small accidental stick movements.
 * The first 13 percent of stick movement is a deadzone, and the remaining 87 percent is stretched back to the full range.
 */
float axis(float a){const float n=clampFloat(a,-1,1);return std::fabs(n)<.13f?0.f:(n>0?1:-1)*(std::fabs(n)-.13f)/.87f;}

/**
 * @brief Change how quickly the camera responds as the stick moves toward its edge.
 * Raising a small input to a larger power makes gentle aiming movements slower without reducing full-stick speed.
 */
float curve(float v,int accel){const float e=1.f+float(accel-1)*.21f;return std::copysign(std::pow(std::fabs(v),e),v);}
}

/**
 * @brief Place five world-fixed cubes roughly ten metres away from the starting position.
 * A small repeatable pseudorandom generator gives varied cube sizes without a separate random-number library.
 */
Scene::Scene(){
    uint32_t state=0x31AD9E5Bu;
    // This tiny generator repeats the same sequence each run, making the five target locations predictable for testing.
    auto rand01=[&](){state^=state<<13;state^=state>>17;state^=state<<5;return float(state&0xffffu)/65535.f;};
    for(size_t i=0;i<targetCubes_.size();++i){
        auto& c=targetCubes_[i];

        const float angle=(2*pi*float(i)/float(targetCubes_.size()))+(rand01()-.5f)*.50f;

        c.x=10.f*std::sin(angle);c.z=10.f*std::cos(angle);
        c.sx=1+2*rand01();c.sy=1+2*rand01();c.sz=1+2*rand01();
    }
}

/**
 * @brief Start calibration again without moving the player or changing their settings.
 */
void Scene::resetMotion(){
    orientation_.reset();
    gizmoAnchorSet_=false;
    smoothedYawRate_=smoothedPitchRate_=0;latestYawRate_=latestPitchRate_=0;
    ds3TiltInitialized_=false;secondsSinceMotionSample_=1.f;
    yawBiasRadiansPerSecond_=pitchBiasRadiansPerSecond_=rollBiasRadiansPerSecond_=0.f;
    stationarySeconds_=0.f;
    previousAccelKnown_=false;
    biasReady_=false;
}

/**
 * @brief Choose one of four settings with Up and Down, then change its value with Left and Right.
 */
void Scene::updateSettings(const Controls& input) {
    if (input.up) selectedSettingIndex_ = (selectedSettingIndex_ + 3) % 4;
    if (input.down) selectedSettingIndex_ = (selectedSettingIndex_ + 1) % 4;

    if (!input.left && !input.right) return;

    // Stick settings start at 1, but both gyro settings allow 0 so that motion can be switched off completely.
    const int minimum = selectedSettingIndex_ < 2 ? 1 : 0;
    const int change = input.right ? 1 : -1;
    int* selectedValue = nullptr;
    switch (selectedSettingIndex_) {
        case 0: selectedValue = &settings_.lookSensitivity; break;
        case 1: selectedValue = &settings_.lookAcceleration; break;
        case 2: selectedValue = &settings_.gyroSensitivity; break;
        case 3: selectedValue = &settings_.gyroSmoothing; break;
    }
    if (selectedValue) *selectedValue = std::clamp(*selectedValue + change, minimum, 10);
}

/**
 * @brief Combine physical motion measurements into a comfortable first-person aiming response.
 * The DS3 only has one physical gyro axis, so vertical aiming also uses how gravity tilts its accelerometer.
 * After a controller has been still, tiny resting gyro errors are subtracted and the remaining movement is smoothed.
 */
void Scene::updateMotionAiming(const MotionSample& motionSample,float deltaSeconds) {
    secondsSinceMotionSample_+=deltaSeconds;
    float yawRate=0,pitchRate=0,rollRate=0;
    if(motionSample.connected&&motionSample.newSample){
        const float sampleSeconds=clampFloat(secondsSinceMotionSample_,.001f,.15f);
        secondsSinceMotionSample_=0;
        motionActive_=(motionSample.gamepad||motionSample.gyroAxes!=0||motionSample.accelAxes!=0);
        if(motionSample.gamepad){

            yawRate=motionSample.yawRadiansPerSecond;
            pitchRate=motionSample.pitchRadiansPerSecond;
            rollRate=motionSample.rollRadiansPerSecond;
        } else if((motionSample.gyroAxes&7)==7){

            float yawDegreesPerSecond=-float(motionSample.gyro[1])/kGyroCountsPerDegreePerSecond;
            float rollDegreesPerSecond=-float(motionSample.gyro[2])/kGyroCountsPerDegreePerSecond;
            float pitchDegreesPerSecond= float(motionSample.gyro[0])/kGyroCountsPerDegreePerSecond;
            if(std::fabs(yawDegreesPerSecond)<1.25f)yawDegreesPerSecond=0;
            if(std::fabs(rollDegreesPerSecond)<1.25f)rollDegreesPerSecond=0;
            if(std::fabs(pitchDegreesPerSecond)<1.25f)pitchDegreesPerSecond=0;
            const float gravityY=float(motionSample.accel[2])/kAccelerationCountsPerG;
            const float gravityZ=-float(motionSample.accel[1])/kAccelerationCountsPerG;
            float gravityLength=std::sqrt(gravityY*gravityY+gravityZ*gravityZ);

            yawRate=-(gravityLength>.2f?(yawDegreesPerSecond*std::fabs(gravityZ/gravityLength)+rollDegreesPerSecond*std::fabs(gravityY/gravityLength)):yawDegreesPerSecond)*rad;
            pitchRate=pitchDegreesPerSecond*rad;
            rollRate=rollDegreesPerSecond*rad;
            // Bloopair identifies a DualShock 4 with controller type 0x12, and this modest 1.1 multiplier keeps its aiming response comfortable.
        if(motionSample.controllerType==0x12){yawRate*=1.1f;pitchRate*=1.1f;}
        } else if(motionSample.controllerType==0x11){
            // Bloopair identifies the DS3 with type 0x11, and that controller reports only physical gyro Y.
            if((motionSample.gyroAxes&0x02u)!=0){

                float yawDegreesPerSecond=float(motionSample.gyro[1])/kGyroCountsPerDegreePerSecond;
                if(std::fabs(yawDegreesPerSecond)<2.5f)yawDegreesPerSecond=0;
                const float gravityY=float(motionSample.accel[2])/kAccelerationCountsPerG;
                const float gravityZ=-float(motionSample.accel[1])/kAccelerationCountsPerG;
                const float gravityLength=std::sqrt(gravityY*gravityY+gravityZ*gravityZ);
                const float localRollRate=yawDegreesPerSecond*rad;
                if(gravityLength>.20f){
                    const float projectedYawRate=localRollRate*gravityZ/gravityLength;
                    // The value 1.41421356 is the square root of two, used to make the tilted one-axis gyro a little more responsive without exceeding its actual measured speed.
                    const float clampedYawRate=std::min(std::fabs(projectedYawRate)*1.41421356f,std::fabs(localRollRate));
                    yawRate=std::copysign(clampedYawRate,projectedYawRate);
                }else yawRate=-localRollRate;
            }
            if(motionSample.accelAxes==7){
                const float ay=float(motionSample.accel[2])/kAccelerationCountsPerG;
                const float az=-float(motionSample.accel[1])/kAccelerationCountsPerG;
                if(std::sqrt(ay*ay+az*az)>.5f){
                    const float tilt=std::atan2(az,-ay);
                    if(ds3TiltInitialized_){
                        float delta=tilt-previousDs3TiltRadians_;
                        while(delta>pi)delta-=2*pi;
                        while(delta<-pi)delta+=2*pi;
                        // Follow only eight percent of the newly measured tilt each sample so small accelerometer vibrations do not jerk the view.
                        pitchRate=-delta*.08f/sampleSeconds;
                        previousDs3TiltRadians_+=delta*.08f;
                    } else {previousDs3TiltRadians_=tilt;ds3TiltInitialized_=true;}
                }
            }
        }

        if(motionSample.gamepad || ((motionSample.gyroAxes&7)==7)) {
            const float ax=float(motionSample.accel[0])/kAccelerationCountsPerG;
            const float ay=float(motionSample.accel[1])/kAccelerationCountsPerG;
            const float az=float(motionSample.accel[2])/kAccelerationCountsPerG;
            const float accelerationMagnitude=std::sqrt(ax*ax+ay*ay+az*az);
            // Compare the current acceleration with the previous one. If the difference is very small and the gyro is nearly still, the controller is probably resting on a surface.
            const float accelerationChange=previousAccelKnown_ ?
                std::sqrt((ax-previousAccel_[0])*(ax-previousAccel_[0]) +
                          (ay-previousAccel_[1])*(ay-previousAccel_[1]) +
                          (az-previousAccel_[2])*(az-previousAccel_[2])) : 0.f;
            previousAccel_[0]=ax;previousAccel_[1]=ay;previousAccel_[2]=az;
            previousAccelKnown_=true;

            const bool controllerIsStill=(motionSample.accelAxes==7) &&
                accelerationMagnitude>.85f && accelerationMagnitude<1.15f && accelerationChange<.02f &&
                std::fabs(yawRate)<.045f && std::fabs(pitchRate)<.045f &&
                std::fabs(rollRate)<.045f;
            if(controllerIsStill) stationarySeconds_+=sampleSeconds;
            else stationarySeconds_=0.f;
            if (stationarySeconds_ > .25f) {
                // A freshly connected controller learns its gyro resting error faster. Once that value settles, it changes much more slowly so intentional small movements are not mistaken for drift.
                const float biasBlendFactor=biasReady_ ?
                    (1.f-std::exp(-.16f*sampleSeconds)) :
                    (1.f-std::exp(-7.f*sampleSeconds));
                yawBiasRadiansPerSecond_+=(yawRate-yawBiasRadiansPerSecond_)*biasBlendFactor;
                pitchBiasRadiansPerSecond_+=(pitchRate-pitchBiasRadiansPerSecond_)*biasBlendFactor;
                rollBiasRadiansPerSecond_+=(rollRate-rollBiasRadiansPerSecond_)*biasBlendFactor;
                if(stationarySeconds_>.85f)biasReady_=true;
            }

            // Subtract the resting sensor error and then discard the last 0.009 radians per second of tiny noise.
            auto removeBiasAndDeadzone=[](float velocity,float bias){
                const float x=velocity-bias;
                constexpr float deadzone=.009f;
                return std::copysign(std::max(0.f,std::fabs(x)-deadzone),x);
            };
            yawRate=removeBiasAndDeadzone(yawRate,yawBiasRadiansPerSecond_);
            pitchRate=removeBiasAndDeadzone(pitchRate,pitchBiasRadiansPerSecond_);
            rollRate=removeBiasAndDeadzone(rollRate,rollBiasRadiansPerSecond_);
        }
        latestYawRate_=yawRate;latestPitchRate_=pitchRate;
    }

    if(secondsSinceMotionSample_>.12f || !motionSample.connected){
        latestYawRate_=latestPitchRate_=0.f;
    }
    motionActive_=motionSample.connected && secondsSinceMotionSample_<.12f &&
                  (motionSample.gamepad || motionSample.gyroAxes!=0 || motionSample.accelAxes!=0);

    const float smoothingResponse=55.f-4.8f*float(settings_.gyroSmoothing);
    // A smoothing value of zero uses the new motion rate immediately. Larger values mix the latest sample into the previous rate more slowly to reduce jitter.
    const float smoothingBlendFactor=settings_.gyroSmoothing==0?1.f:(1.f-std::exp(-smoothingResponse*deltaSeconds));
    smoothedYawRate_+=(latestYawRate_-smoothedYawRate_)*smoothingBlendFactor;
    smoothedPitchRate_+=(latestPitchRate_-smoothedPitchRate_)*smoothingBlendFactor;
    if(settings_.gyroSensitivity>0 && orientation_.calibrated()){
        const float gyroSensitivityScale=.20f*float(settings_.gyroSensitivity);

        // The screen is 1280 pixels wide and 720 pixels tall. Their ratio is 1.777..., which we round to 1.8 to make horizontal gyro aiming cover a wider view than vertical gyro aiming.
        constexpr float horizontalMultiplier=1.8f;
        cameraYawRadians_+=smoothedYawRate_*gyroSensitivityScale*horizontalMultiplier*deltaSeconds;

        cameraPitchRadians_-=smoothedPitchRate_*gyroSensitivityScale*deltaSeconds;
    }
}

/**
 * @brief Advance a single frame of game movement and remember the calibrated gizmo direction.
 * @param input Buttons, sticks, and motion from the currently selected controller.
 * @param deltaSeconds The time elapsed since the previous frame, measured in seconds.
 */
void Scene::update(const Controls& input,float deltaSeconds){
    deltaSeconds=clampFloat(deltaSeconds,.001f,.20f);
    if(previousControllerChannel_!=input.selectedChannel || (input.motion.connected && previousControllerType_!=input.motion.controllerType)){
        resetMotion();previousControllerChannel_=input.selectedChannel;previousControllerType_=input.motion.controllerType;
    }
    if(input.calibrate)resetMotion();
    orientation_.update(input.motion,deltaSeconds);
    updateSettings(input);
    const float lx=axis(input.leftX),ly=axis(input.leftY);
    const float rx=curve(axis(input.rightX),settings_.lookAcceleration);
    const float ry=curve(axis(input.rightY),settings_.lookAcceleration);
    // Even at sensitivity 1, the stick can turn at 0.61 radians per second. Each higher setting adds 0.26 radians per second, so full stick movement always has a predictable maximum speed.
    const float stickRate=(.35f+.26f*settings_.lookSensitivity);
    cameraYawRadians_+=rx*stickRate*deltaSeconds;
    cameraPitchRadians_+=ry*stickRate*deltaSeconds;
    updateMotionAiming(input.motion,deltaSeconds);
    cameraPitchRadians_=clampFloat(cameraPitchRadians_,-1.46f,1.46f);
    // Walking speed is four metres per second. The camera remains two metres above the floor regardless of the direction of movement.
    const float speed=4.f;
    cameraPositionX_+=(lx*std::cos(cameraYawRadians_)+ly*std::sin(cameraYawRadians_))*speed*deltaSeconds;
    cameraPositionZ_+=(-lx*std::sin(cameraYawRadians_)+ly*std::cos(cameraYawRadians_))*speed*deltaSeconds;

    if(orientation_.calibrated() && !gizmoAnchorSet_){
        gizmoAnchorYaw_=cameraYawRadians_;
        gizmoAnchorPitch_=cameraPitchRadians_;
        gizmoAnchorSet_=true;
    }
}

}
