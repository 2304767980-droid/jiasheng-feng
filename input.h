#pragma once
#include <cstdint>
struct input_event { struct timeval time; uint16_t type; uint16_t code; int32_t value; };
struct input_id { uint16_t bustype, vendor, product, version; };
struct input_absinfo { int32_t value, minimum, maximum, fuzz, flat, resolution; };
#define EV_SYN 0
#define EV_KEY 1
#define EV_ABS 3
#define SYN_REPORT 0
#define BTN_TOUCH 0x14a
#define ABS_X 0
#define ABS_Y 1
#define ABS_PRESSURE 0x18
#define ABS_MT_SLOT 0x2f
#define ABS_MT_TOUCH_MAJOR 0x30
#define ABS_MT_POSITION_X 0x35
#define ABS_MT_POSITION_Y 0x36
#define ABS_MT_TRACKING_ID 0x39
#define ABS_MT_PRESSURE 0x3a
#define BUS_VIRTUAL 0x06
