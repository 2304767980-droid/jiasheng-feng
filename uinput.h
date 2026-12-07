#pragma once
#include <cstdint>
#include <linux/input.h>
#define UI_DEV_CREATE 1
#define UI_DEV_DESTROY 2
#define UI_DEV_SETUP 3
#define UI_ABS_SETUP 4
#define UI_SET_EVBIT 5
#define UI_SET_KEYBIT 6
#define UI_SET_ABSBIT 7
#define UINPUT_MAX_NAME_SIZE 80
struct uinput_abs_setup { uint16_t code; uint8_t pad[2]; struct input_absinfo absinfo; };
struct uinput_setup { struct input_id id; char name[UINPUT_MAX_NAME_SIZE]; uint32_t ff_effects_max; };
