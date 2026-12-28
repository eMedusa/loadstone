#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef enum ScePadButtonDataOffset {
    SCE_PAD_BUTTON_L3 = 0x00000002,
    SCE_PAD_BUTTON_R3 = 0x00000004,
    SCE_PAD_BUTTON_OPTIONS = 0x00000008,
    SCE_PAD_BUTTON_UP = 0x00000010,
    SCE_PAD_BUTTON_RIGHT = 0x00000020,
    SCE_PAD_BUTTON_DOWN = 0x00000040,
    SCE_PAD_BUTTON_LEFT = 0x00000080,
    SCE_PAD_BUTTON_L2 = 0x00000100,
    SCE_PAD_BUTTON_R2 = 0x00000200,
    SCE_PAD_BUTTON_L1 = 0x00000400,
    SCE_PAD_BUTTON_R1 = 0x00000800,
    SCE_PAD_BUTTON_TRIANGLE = 0x00001000,
    SCE_PAD_BUTTON_CIRCLE = 0x00002000,
    SCE_PAD_BUTTON_CROSS = 0x00004000,
    SCE_PAD_BUTTON_SQUARE = 0x00008000,
    SCE_PAD_BUTTON_TOUCH_PAD = 0x00100000,
    SCE_PAD_BUTTON_INTERCEPTED = 0x80000000
} ScePadButtonDataOffset;

typedef struct ScePadAnalogStick {
    uint8_t x;
    uint8_t y;
} ScePadAnalogStick;

typedef struct ScePadAnalogButtons {
    uint8_t l2;
    uint8_t r2;
    uint8_t padding[2];
} ScePadAnalogButtons;

typedef struct SceFQuaternion {
    float x, y, z, w;
} SceFQuaternion;

typedef struct SceFVector3 {
    float x, y, z;
} SceFVector3;

typedef struct ScePadTouch {
    uint16_t x;
    uint16_t y;
    uint8_t id;
    uint8_t reserve[3];
} ScePadTouch;

typedef struct ScePadTouchData {
    uint8_t touchNum;
    uint8_t reserve[3];
    uint32_t reserve1;
    ScePadTouch touch[2];
} ScePadTouchData;

typedef struct ScePadExtensionUnitData {
    uint32_t extensionUnitId;
    uint8_t reserve[1];
    uint8_t dataLength;
    uint8_t data[10];
} ScePadExtensionUnitData;

typedef struct ScePadData {
    uint32_t buttons;
    ScePadAnalogStick leftStick;
    ScePadAnalogStick rightStick;
    ScePadAnalogButtons analogButtons;
    SceFQuaternion orientation;
    SceFVector3 acceleration;
    SceFVector3 angularVelocity;
    ScePadTouchData touchData;
    bool connected;
    uint64_t timestamp;
    ScePadExtensionUnitData extensionUnitData;
    uint8_t connectedCount;
    uint8_t reserve[2];
    uint8_t deviceUniqueDataLen;
    uint8_t deviceUniqueData[12];
} ScePadData;

#ifdef __cplusplus
static_assert(offsetof(ScePadData, buttons) == 0, "ScePadData.buttons ABI");
static_assert(offsetof(ScePadData, leftStick) == 4, "ScePadData.leftStick ABI");
static_assert(offsetof(ScePadData, analogButtons) == 8, "ScePadData.analogButtons ABI");
static_assert(offsetof(ScePadData, orientation) == 12, "ScePadData.orientation ABI");
static_assert(offsetof(ScePadData, touchData) == 52, "ScePadData.touchData ABI");
static_assert(offsetof(ScePadData, connected) == 76, "ScePadData.connected ABI");
static_assert(offsetof(ScePadData, timestamp) == 80, "ScePadData.timestamp ABI");
static_assert(offsetof(ScePadData, extensionUnitData) == 88, "ScePadData.extensionUnitData ABI");
static_assert(offsetof(ScePadData, connectedCount) == 104, "ScePadData.connectedCount ABI");
static_assert(offsetof(ScePadData, deviceUniqueData) == 108, "ScePadData.deviceUniqueData ABI");
static_assert(sizeof(ScePadData) == 120, "ScePadData size ABI");
#endif

#ifdef __cplusplus
extern "C" {
#endif
int scePadReadState(int32_t handle, ScePadData* data);
#ifdef __cplusplus
}
#endif
