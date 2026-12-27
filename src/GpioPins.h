#ifndef GPIOPINS_H
#define GPIOPINS_H
#include <stdint.h>

enum class gpio_chip_t : uint8_t { esp32, s2, s3, c3, other };

// Pins wired to the flash chip or the PSRAM. The SDK still counts them as valid
// GPIOs, but driving one cuts the program off from its own code and the board resets.
static inline bool pinHoldsMemory(gpio_chip_t chip, uint8_t pin, bool psram) {
  switch(chip) {
    case gpio_chip_t::esp32: return (pin >= 6 && pin <= 11) || (psram && (pin == 16 || pin == 17));
    case gpio_chip_t::s2:
    case gpio_chip_t::s3: return (pin >= 27 && pin <= 32) || (psram && pin == 26);
    case gpio_chip_t::c3: return pin >= 14 && pin <= 17; // 12 and 13 are free in DIO mode.
    default: return false;
  }
}

#endif
