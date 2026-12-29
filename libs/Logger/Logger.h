#pragma once

#include <Arduino.h>
#define __DEBUG__

#if defined(ESP8266)

#if defined(__DEBUG__)
#define DEBUG(...) Serial.print("[ DEBUG ] - ");Serial.printf(__VA_ARGS__);
#else
#define DEBUG(...)
#endif

#define INFO(...) Serial.print("[ INFO ] - ");Serial.printf(__VA_ARGS__);
#define PRINTF(...) Serial.printf(__VA_ARGS__);
#define ERROR(...) Serial.print("[ ERROR ] - ");Serial.printf(__VA_ARGS__);
#define WARN(...) Serial.print("[ WARNING ] - ");Serial.printf(__VA_ARGS__);

#elif defined(ESP32)
#if defined(__DEBUG__)
#define DEBUG(...) printf("[ DEBUG ] - ");printf(__VA_ARGS__);
#else
#define DEBUG(...) ";"
#endif

#define INFO(...)  printf("[ INFO ] - ");printf(__VA_ARGS__);
#define PRINTF(...) printf(__VA_ARGS__);
#define ERROR(...) printf("[ ERROR ] - ");printf(__VA_ARGS__);
#define WARN(...)  printf("[ WARNING ] - ");printf(__VA_ARGS__);

#endif


inline void debugPrint(uint8_t* data, size_t len) {
#ifndef __DEBUG__
  return;
#endif

  DEBUG("Data-(%d bytes): ", len);

  for (size_t i = 0; i < len; i++) {
    PRINTF("%02x ", data[i]);
  }
  PRINTF("\n");
};
