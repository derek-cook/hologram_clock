#include "ClockDisplay.h"

void initializeDisplay(TFT_eSPI &display, uint8_t brightness) {
  // Preserve the existing initialization order and hardware configuration.
  display.invertDisplay(1);
  display.setRotation(4); // Prism version; 2 is used for the no-prism version.
  display.init();
  pinMode(TFT_BL, OUTPUT);
  analogWrite(TFT_BL, brightness);
  display.setTextFont(1);
}
