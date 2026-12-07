#pragma once
#include <cstdint>
struct ANativeWindow { int dummy; };
typedef struct ANativeWindow ANativeWindow;
void ANativeWindow_release(ANativeWindow*);
