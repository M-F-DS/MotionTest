#include "ControllerInput.hpp"
#include <padscore/wpad.h>
#include <algorithm>
#include <cstdlib>
#include <cmath>
#include <cstring>
#include <malloc.h>

namespace motiontest {
namespace {
constexpr uint32_t kDpadUp = 1u << 0;
constexpr uint32_t kDpadDown = 1u << 1;
constexpr uint32_t kDpadLeft = 1u << 2;
constexpr uint32_t kDpadRight = 1u << 3;
constexpr uint8_t kGetVersionFunction = 0;
constexpr uint8_t kGetControllerInfoFunction = 4;
constexpr uint8_t kReadMotionFunction = 12;

/**
 * @brief Find the console’s internal wireless-controller table.
 * This relies on the current Wii U WPAD memory layout and must not be treated as a general pointer-reading technique.
 */
uint8_t* wpadInternalData(){
    uint8_t** ptr=nullptr;
    WPADGetPowerSaveMode(WPAD_CHAN_0);
    asm volatile("or %0, 0, 0" : "=r"(ptr));
    return ptr ? *ptr : nullptr;
}

/**
 * @brief Convert the visible controller channel into the Bluetooth identifier Bloopair needs.
 * The hexadecimal offsets come from the Wii U WPAD controller table and are not ordinary array indices.
 */
uint8_t bluetoothHandleForChannel(int channel){
    uint8_t* controllerTable = wpadInternalData();
    // Each controller record is 0xC28 bytes long and its Bluetooth handle is stored at offset 0x90B.
    // The value 0xFF means that no usable Bluetooth identifier was found.
    return controllerTable && channel >= 0 && channel < 4 ? controllerTable[channel * 0xc28 + 0x90b] : 0xff;
}

/**
 * @brief Check whether a controller reports the Classic Controller extension type.
 */
bool isClassic(uint32_t ext) {
    return ext==WPAD_EXT_CLASSIC || ext==WPAD_EXT_MPLUS_CLASSIC;
}

/**
 * @brief Check whether a wireless controller provides the sticks and buttons we need.
 */
bool isUsable(uint32_t ext) {
    return ext==WPAD_EXT_PRO_CONTROLLER || isClassic(ext);
}

/**
 * @brief Detect Start or Plus on whichever wireless controller layout is connected.
 */
bool plusHeld(const KPADStatus& s){
    if(s.extensionType==WPAD_EXT_PRO_CONTROLLER) return (s.pro.hold&WPAD_PRO_BUTTON_PLUS)!=0;
    if(isClassic(s.extensionType)) return (s.classic.hold&WPAD_CLASSIC_BUTTON_PLUS)!=0;
    return (s.hold&WPAD_BUTTON_PLUS)!=0;
}

/**
 * @brief Detect Select or Minus on whichever wireless controller layout is connected.
 */
bool minusHeld(const KPADStatus& s){
    if(s.extensionType==WPAD_EXT_PRO_CONTROLLER)return (s.pro.hold&WPAD_PRO_BUTTON_MINUS)!=0;
    if(isClassic(s.extensionType))return (s.classic.hold&WPAD_CLASSIC_BUTTON_MINUS)!=0;
    return (s.hold&WPAD_BUTTON_MINUS)!=0;
}
}

/**
 * @brief Start KPAD and open the motion-enabled Bloopair communication service when present.
 */
void ControllerInput::initialize(){
    KPADInit();
    reconfigure();
    ios_=IOS_Open("/dev/usb/btrm",(IOSOpenMode)0);
    if(ios_>=0){
        // The hexadecimal alignment 0x40 means 64 bytes, which is required for memory shared with IOS.
        ipc_=static_cast<Ipc*>(memalign(0x40,sizeof(Ipc)));
        if(!ipc_ || requestBloopairReport(kGetVersionFunction,-1,nullptr,0)<0){
            if(ipc_){free(ipc_);ipc_=nullptr;}
            IOS_Close(ios_);ios_=-1;
        }
    }
}

/**
 * @brief Allow Wii U Pro Controller input on all four wireless channels.
 * This setup is important for Bluetooth controllers to reconnect after HOME or after being switched on.
 */
void ControllerInput::reconfigure(){
    WPADEnableURCC(1);
    KPADSetMaxControllers(kChannels);
    for(unsigned i=0;i<kChannels;++i){
        controllerInfoKnown_[i]=false; seqKnown_[i]=false;
        infoRetryFrames_[i]=0; motionRetryFrames_[i]=0;
        wirelessConnected_[i]=false;
        previousWirelessPlus_[i]=false;previousWirelessMinus_[i]=false;pendingWirelessPlusSeconds_[i]=0.f;
    }
}

/**
 * @brief Close Bloopair communication and stop controller polling.
 */
void ControllerInput::shutdown(){
    if(ipc_){free(ipc_);ipc_=nullptr;}
    if(ios_>=0){IOS_Close(ios_);ios_=-1;}
    KPADShutdown();
}

/**
 * @brief Read one fixed-size report using the Wii U IOS request interface.
 * The request is placed in aligned memory because the console shares this buffer with a different processor.
 * A report is copied only if the reported byte count matches the expected structure size.
 */
int32_t ControllerInput::requestBloopairReport(uint8_t func,int channel,void* output,uint32_t len){
    if(ios_<0||!ipc_)return -1;
    std::memset(ipc_,0,sizeof(Ipc));
    // The hexadecimal value 0x10 selects Bloopair's library of controller functions, and function 12 requests the motion report.
    ipc_->request.lib=0x10;ipc_->request.func=func;
    ipc_->vecs[0].vaddr=&ipc_->request;ipc_->vecs[0].len=sizeof(Request);
    ipc_->vecs[1].vaddr=&ipc_->response;ipc_->vecs[1].len=sizeof(Response);
    if(channel>=0){
        const uint8_t id=bluetoothHandleForChannel(channel);
        if(id==0xff)return -2;
        ipc_->request.data[0]=id;
    }
    const int32_t result=IOS_Ioctlv(ios_,0,1,1,ipc_->vecs);
    if(result>=0 && output && uint32_t(result)==len)
        std::memcpy(output,ipc_->response.data,len);
    return result;
}

/**
 * @brief Choose a player controller, read its sticks and buttons, and fetch new motion samples.
 * All four wireless channels are examined so a controller that connects later can still claim the player slot.
 * Repeated motion sequence numbers are not treated as new sensor samples.
 */
Controls ControllerInput::poll(float deltaSeconds){
    Controls controls{};

    for(unsigned channelIndex=0;channelIndex<kChannels;++channelIndex){
        KPADStatus samples[4]{};
        KPADError wirelessReadError=KPAD_ERROR_NO_SAMPLES;
        const uint32_t reportsRead=KPADReadEx(static_cast<KPADChan>(channelIndex),samples,4,&wirelessReadError);
        if(reportsRead && wirelessReadError==KPAD_ERROR_OK && samples[0].error==KPAD_ERROR_OK){
            wirelessStatus_[channelIndex]=samples[0];wirelessConnected_[channelIndex]=true;
        }else if(wirelessReadError==KPAD_ERROR_INVALID_CONTROLLER ||
                 wirelessReadError==KPAD_ERROR_WPAD_UNINIT || wirelessReadError==KPAD_ERROR_UNINITIALIZED){

            wirelessConnected_[channelIndex]=false;
        }
        if(!wirelessConnected_[channelIndex]){
            wirelessConnected_[channelIndex]=false;controllerInfoKnown_[channelIndex]=false;seqKnown_[channelIndex]=false;
            previousWirelessPlus_[channelIndex]=false;motionRetryFrames_[channelIndex]=0;infoRetryFrames_[channelIndex]=0;
        }

        const bool plusPressed = wirelessConnected_[channelIndex] && plusHeld(wirelessStatus_[channelIndex]);
        // Remember a Start press for 0.75 seconds. A controller may finish identifying itself a moment after the button was pressed, and this short window lets it claim the player slot anyway.
        if(plusPressed && !previousWirelessPlus_[channelIndex]) pendingWirelessPlusSeconds_[channelIndex]=.75f;
        else pendingWirelessPlusSeconds_[channelIndex]=std::max(0.f,pendingWirelessPlusSeconds_[channelIndex]-deltaSeconds);
        if(pendingWirelessPlusSeconds_[channelIndex]>0 && wirelessConnected_[channelIndex] && isUsable(wirelessStatus_[channelIndex].extensionType)
           && selectedController_!=int(channelIndex)){
            selectedController_=int(channelIndex);
            previousDpadButtons_=0;
            std::fill(std::begin(repeatTimers_),std::end(repeatTimers_),0.f);
            pendingWirelessPlusSeconds_[channelIndex]=0.f;

        }
        previousWirelessPlus_[channelIndex]=plusPressed;
    }
    VPADStatus gamePadReport{}; VPADReadError gamePadReadError=VPAD_READ_SUCCESS;
    bool gamePadHasFreshSample=false;
    if(VPADRead(VPAD_CHAN_0,&gamePadReport,1,&gamePadReadError)>0 && gamePadReadError==VPAD_READ_SUCCESS){
        gamePadStatus_=gamePadReport;gamePadConnected_=true;gamePadHasFreshSample=true;
    }else if(gamePadReadError==VPAD_READ_INVALID_CONTROLLER || gamePadReadError==VPAD_READ_UNINITIALIZED){
        gamePadConnected_=false;
    }
    const bool gamePadPlusPressed=gamePadConnected_ && (gamePadStatus_.hold&VPAD_BUTTON_PLUS)!=0;
    if(gamePadPlusPressed && !previousGamePadPlus_){
        selectedController_=-1;previousDpadButtons_=0;
        std::fill(std::begin(repeatTimers_),std::end(repeatTimers_),0.f);

    }
    previousGamePadPlus_=gamePadPlusPressed;

    // Decide whether a wireless controller currently has a complete and usable stick-and-button layout.
    const auto available=[&](int ch){
        return ch>=0 && ch<int(kChannels) && wirelessConnected_[ch]
               && isUsable(wirelessStatus_[ch].extensionType);
    };

    if(selectedController_>=0 && !available(selectedController_)){

        selectedController_=-1;previousDpadButtons_=0;
    }
    const int activeChannel=selectedController_;
    controls.selectedChannel=activeChannel;
    uint32_t dpadMask=0;
    if(available(activeChannel)){
        const KPADStatus& status=wirelessStatus_[activeChannel];
        const bool minusHeldNow=minusHeld(status);
        controls.calibrate=minusHeldNow && !previousWirelessMinus_[activeChannel];
        previousWirelessMinus_[activeChannel]=minusHeldNow;
        if(status.extensionType==WPAD_EXT_PRO_CONTROLLER){
            controls.leftX=status.pro.leftStick.x;controls.leftY=status.pro.leftStick.y;
            controls.rightX=status.pro.rightStick.x;controls.rightY=status.pro.rightStick.y;
            if(status.pro.hold&WPAD_PRO_BUTTON_UP)dpadMask|=kDpadUp;
            if(status.pro.hold&WPAD_PRO_BUTTON_DOWN)dpadMask|=kDpadDown;
            if(status.pro.hold&WPAD_PRO_BUTTON_LEFT)dpadMask|=kDpadLeft;
            if(status.pro.hold&WPAD_PRO_BUTTON_RIGHT)dpadMask|=kDpadRight;
        }else{
            controls.leftX=status.classic.leftStick.x;controls.leftY=status.classic.leftStick.y;
            controls.rightX=status.classic.rightStick.x;controls.rightY=status.classic.rightStick.y;
            if(status.classic.hold&WPAD_CLASSIC_BUTTON_UP)dpadMask|=kDpadUp;
            if(status.classic.hold&WPAD_CLASSIC_BUTTON_DOWN)dpadMask|=kDpadDown;
            if(status.classic.hold&WPAD_CLASSIC_BUTTON_LEFT)dpadMask|=kDpadLeft;
            if(status.classic.hold&WPAD_CLASSIC_BUTTON_RIGHT)dpadMask|=kDpadRight;
        }
        if(ios_>=0){
            if(!controllerInfoKnown_[activeChannel] && infoRetryFrames_[activeChannel]==0){
                ControllerInfo info{};
                const int result=requestBloopairReport(kGetControllerInfoFunction,activeChannel,&info,sizeof(info));
                if(result==int(sizeof(info))){
                    controllerInfoKnown_[activeChannel]=true;type_[activeChannel]=info.type;
                    seqKnown_[activeChannel]=false;motionRetryFrames_[activeChannel]=0;

                }else{
                    infoRetryFrames_[activeChannel]=60;
                }
            }
            if(infoRetryFrames_[activeChannel]>0)--infoRetryFrames_[activeChannel];
            if(controllerInfoKnown_[activeChannel]){
                if(motionRetryFrames_[activeChannel])--motionRetryFrames_[activeChannel];
                else{
                    Report motionReport{};
                    const int result=requestBloopairReport(kReadMotionFunction,activeChannel,&motionReport,sizeof(motionReport));
                    if(result==int(sizeof(motionReport))){
                        controls.motion.connected=true;
                        controls.motion.controllerType=type_[activeChannel];
                        controls.motion.sequence=motionReport.sequence;
                        controls.motion.gyroAxes=motionReport.gyroAxes;controls.motion.accelAxes=motionReport.accelAxes;
                        std::memcpy(controls.motion.gyro,motionReport.gyro,sizeof(motionReport.gyro));
                        std::memcpy(controls.motion.accel,motionReport.accel,sizeof(motionReport.accel));
                        controls.motion.newSample=!seqKnown_[activeChannel]||seq_[activeChannel]!=motionReport.sequence;
                        seqKnown_[activeChannel]=true;seq_[activeChannel]=motionReport.sequence;
                    } else {
                        // If motion is unavailable, wait about sixty frames before trying again instead of sending the same failed request every frame.
                        if (result == -4) motionRetryFrames_[activeChannel] = 60;
                        if (result == -2) {
                            controllerInfoKnown_[activeChannel] = false;
                            infoRetryFrames_[activeChannel] = 60;
                        }
                    }
                }
            }
        }
    }else if(gamePadConnected_){
        const VPADStatus& status=gamePadStatus_;
        const bool minusHeldNow=(status.hold&VPAD_BUTTON_MINUS)!=0;
        controls.calibrate=minusHeldNow && !previousGamePadMinus_;
        previousGamePadMinus_=minusHeldNow;
        controls.leftX=status.leftStick.x;controls.leftY=status.leftStick.y;
        controls.rightX=status.rightStick.x;controls.rightY=status.rightStick.y;
        if(status.hold&VPAD_BUTTON_UP)dpadMask|=kDpadUp;
        if(status.hold&VPAD_BUTTON_DOWN)dpadMask|=kDpadDown;
        if(status.hold&VPAD_BUTTON_LEFT)dpadMask|=kDpadLeft;
        if(status.hold&VPAD_BUTTON_RIGHT)dpadMask|=kDpadRight;

        if(gamePadHasFreshSample){
            const float gy=status.accelorometer.acc.y, gz=status.accelorometer.acc.z;
            const float l=std::sqrt(gy*gy+gz*gz);
            float horizontal=-status.gyro.z;
            if(l>=.20f){
                const float projected=(status.gyro.y*gy+status.gyro.z*gz)/l;
                const float maxRate=std::sqrt(status.gyro.y*status.gyro.y+status.gyro.z*status.gyro.z);
                // The square root of two is about 1.41421356, providing a modest gain for diagonal tilting while limiting the result to the real gyro speed.
                horizontal=std::copysign(std::min(std::fabs(projected)*1.41421356f,maxRate),projected);
            }
            controls.motion.connected=true;controls.motion.newSample=true;
            controls.motion.gamepad=true;controls.motion.controllerType=0xfe;
            controls.motion.bodyGyro[0]=status.gyro.x*kRadiansPerRevolution;
            controls.motion.bodyGyro[1]=status.gyro.y*kRadiansPerRevolution;
            controls.motion.bodyGyro[2]=status.gyro.z*kRadiansPerRevolution;

            // Store GamePad acceleration in the same integer units that Bloopair uses for Sony controllers.
            const auto toAccel=[](float g)->int16_t{
                return int16_t(std::max(-32768.f,std::min(32767.f,g*kAccelerationCountsPerG)));
            };
            controls.motion.accel[0]=toAccel(status.accelorometer.acc.x);
            controls.motion.accel[1]=toAccel(status.accelorometer.acc.y);
            controls.motion.accel[2]=toAccel(status.accelorometer.acc.z);
            controls.motion.accelAxes=7;
            controls.motion.yawRadiansPerSecond=horizontal*kRadiansPerRevolution;
            controls.motion.pitchRadiansPerSecond=status.gyro.x*kRadiansPerRevolution;
            controls.motion.rollRadiansPerSecond=status.gyro.z*kRadiansPerRevolution;
            controls.motion.sequence=++vpadSequence_;
        }
    }
    // The first press changes a setting immediately, then holding the button repeats after 0.32 seconds and every 0.13 seconds afterward.
    const uint32_t directionButtons[4]={kDpadUp,kDpadDown,kDpadLeft,kDpadRight};
    bool directionPressed[4]{};
    for(int channelIndex=0;channelIndex<4;++channelIndex){
        if(!(dpadMask&directionButtons[channelIndex])){repeatTimers_[channelIndex]=0;continue;}
        if(!(previousDpadButtons_&directionButtons[channelIndex])){directionPressed[channelIndex]=true;repeatTimers_[channelIndex]=.32f;}
        else if((repeatTimers_[channelIndex]-=deltaSeconds)<=0){directionPressed[channelIndex]=true;repeatTimers_[channelIndex]=.13f;}
    }
    controls.up=directionPressed[0];controls.down=directionPressed[1];controls.left=directionPressed[2];controls.right=directionPressed[3];
    previousDpadButtons_=dpadMask;
    return controls;
}
}
