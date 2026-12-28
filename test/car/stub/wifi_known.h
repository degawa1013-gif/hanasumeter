#pragma once
#include <stdbool.h>
#define WIFI_KNOWN_AUTH_PSK 1
bool wifi_known_remember(const char *, const char *, int, int);
