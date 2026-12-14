#pragma once
#include <Arduino.h>
//Spi pins
constexpr int PIN_SCK  = 7;
constexpr int PIN_MISO = 8;
constexpr int PIN_MOSI = 9;

//MIcroSD pins
constexpr int PIN_SD_CS = 21;

//E-paper pins
constexpr int PIN_EPD_CS   = 1;
constexpr int PIN_EPD_DC   = 2;
constexpr int PIN_EPD_RST  = 3;
constexpr int PIN_EPD_BUSY = 4;

//Button pins
constexpr int PIN_BTN_NEXT = 5;
constexpr int PIN_BTN_PREV = 6;
constexpr int PIN_LED      = 43;
//Frequencies
constexpr uint32_t SD_HZ  = 20000000;
constexpr uint32_t EPD_HZ = 4000000;
//Max values
constexpr size_t MAX_SPELLS    = 1000;
constexpr size_t MAX_COMMANDS  = 1200;
constexpr size_t MAX_ROW_BYTES = 16384;
