#pragma once
#include "MotionScene.hpp"
#include <coreinit/ios.h>
#include <padscore/kpad.h>
#include <vpad/input.h>
#include <cstdint>

namespace motiontest {
/**
 * @brief Connect controller buttons, sticks, and motion reports to the scene.
 * The GamePad is read through VPAD, while wireless controllers are read through KPAD and motion-enabled Bloopair.
 */
class ControllerInput {
public:

    /**
     * @brief Start the controller systems and try opening the optional Bloopair motion service.
     */
    void initialize();

    /**
     * @brief Restore wireless controller support after the HOME menu closes.
     */
    void reconfigure();

    /**
     * @brief Close controller resources before the application exits.
     */
    void shutdown();

    /**
     * @brief Read all controller channels and return the currently selected player’s input.
     * Pressing Start or Plus on a connected wireless controller selects it, even after it disconnects and reconnects.
     */
    Controls poll(float deltaSeconds);
private:
    static constexpr unsigned kChannels=4;

    /**
     * @brief Describe the exact binary shapes expected by the Bloopair IOS request interface.
     * The 4096-byte arrays are storage space for messages, and the extra padding keeps the shared-memory layout compatible with IOS.
     * Changing this layout would make the two processors disagree about where the message starts and ends.
     */
    struct __attribute__((packed)) Request {
        uint8_t data[4096];
        uint8_t lib;
        uint8_t func;
        uint16_t padding;
        uint32_t reserved;
    };
    struct __attribute__((packed)) Response {
        uint8_t data[4096];
        uint8_t padding[12];
    };
    struct Ipc {
        IOSVec vecs[2];
        uint8_t padding[104];
        Request request;
        uint8_t padding1[120];
        Response response;
        uint8_t padding2[116];
    };
    struct ControllerInfo {
        uint8_t type;
        uint16_t vendorId, productId;
    };
    struct Report {
        int16_t gyro[3], accel[3];
        uint16_t timestamp, sequence, rawGyro;
        uint8_t gyroAxes, accelAxes;
    };
    static_assert(sizeof(ControllerInfo)==6,"Bloopair controller info ABI mismatch");
    static_assert(sizeof(Report)==20,"Bloopair motion ABI mismatch");
    IOSHandle ios_=-1;
    Ipc* ipc_=nullptr;
    uint8_t type_[kChannels]{};
    bool controllerInfoKnown_[kChannels]{};
    uint16_t seq_[kChannels]{};
    bool seqKnown_[kChannels]{};
    unsigned infoRetryFrames_[kChannels]{};
    unsigned motionRetryFrames_[kChannels]{};
    uint16_t vpadSequence_=0;
    int selectedController_ = -1;
    bool previousWirelessPlus_[kChannels]{};
    float pendingWirelessPlusSeconds_[kChannels]{};
    bool previousGamePadPlus_ = false;
    bool previousGamePadMinus_ = false;
    bool previousWirelessMinus_[kChannels]{};
    KPADStatus wirelessStatus_[kChannels]{};
    bool wirelessConnected_[kChannels]{};
    VPADStatus gamePadStatus_{};
    bool gamePadConnected_=false;
    uint32_t previousDpadButtons_=0;
    float repeatTimers_[4]{};

    /**
     * @brief Send a binary request to Bloopair and copy the returned report into memory.
     * This low-level path is used only because we need to read our experimental motion report from the connected Wii U controller slot.
     */
    int32_t requestBloopairReport(uint8_t func,int channel,void* output,uint32_t len);
};
}
