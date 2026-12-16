#pragma once
#include <Arduino.h>

extern String gFactoryMac; // factory Ethernet MAC, shown in the settings page

void webStart();
void webLoop();
