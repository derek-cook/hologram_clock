#pragma once

#include <Arduino.h>
#include <TFT_eSPI.h>

// Initialize the existing ST7789 hardware with the clock's prism orientation.
void initializeDisplay(TFT_eSPI &display, uint8_t brightness = 255);
