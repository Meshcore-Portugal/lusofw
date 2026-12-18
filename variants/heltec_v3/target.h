#pragma once

#define RADIOLIB_STATIC_ONLY 1
#include <RadioLib.h>
#include <helpers/radiolib/RadioLibWrappers.h>
#include <HeltecV3Board.h>
#include <helpers/radiolib/CustomSX1262Wrapper.h>
#include <helpers/AutoDiscoverRTCClock.h>
#include <helpers/SensorManager.h>
#include <helpers/sensors/EnvironmentSensorManager.h>
#ifdef DISPLAY_CLASS
  #include <helpers/ui/SSD1306Display.h>
  #include <helpers/ui/MomentaryButton.h>
  #include <UITask.h>   // needs -I(nclude) path setting
#endif

extern HeltecV3Board board;
extern WRAPPER_CLASS radio_driver;
extern AutoDiscoverRTCClock rtc_clock;
extern EnvironmentSensorManager sensors;

#ifdef DISPLAY_CLASS
  extern DISPLAY_CLASS display;
  extern MomentaryButton user_btn;
  extern UITask ui_task;
#endif

bool radio_init();
mesh::LocalIdentity radio_new_identity();

#ifdef LUSOFW_GDFU_TARGET
// GDFU radio update target ("start gdfu"): { NSS, RESET, BUSY, DIO1, RXEN, reset delay ms,
//   SCK, MISO, MOSI, profile, board ID, LED }. The SX1262 RESET is GPIO12 on the V3.
// Board ID 9: heltec_v3 in the GDFU board list.
  #ifndef GDFU_TARGET_PROFILE
    #define GDFU_TARGET_PROFILE 2
  #endif
  #define GDFU_TARGET_BOARD_CONFIG  { P_LORA_NSS, 12, P_LORA_BUSY, P_LORA_DIO_1, -1, 15, \
                                      P_LORA_SCLK, P_LORA_MISO, P_LORA_MOSI, GDFU_TARGET_PROFILE, 9, P_LORA_TX_LED }
#endif
