// Unit tests for pinHoldsMemory (src/GpioPins.h): a relay or the radio must never be
// put on a pin that belongs to the flash chip or the PSRAM.
#include <unity.h>

#include <initializer_list>

#include "GpioPins.h"

void setUp(void) {}
void tearDown(void) {}

static void test_esp32_flash_pins(void) {
  for(uint8_t pin = 0; pin < 40; pin++)
    TEST_ASSERT_EQUAL(pin >= 6 && pin <= 11, pinHoldsMemory(gpio_chip_t::esp32, pin, false));
}

static void test_esp32_psram_pins(void) {
  TEST_ASSERT_TRUE(pinHoldsMemory(gpio_chip_t::esp32, 16, true));
  TEST_ASSERT_TRUE(pinHoldsMemory(gpio_chip_t::esp32, 17, true));
  TEST_ASSERT_FALSE(pinHoldsMemory(gpio_chip_t::esp32, 18, true));
}

static void test_s2_and_s3(void) {
  for(gpio_chip_t chip : { gpio_chip_t::s2, gpio_chip_t::s3 }) {
    TEST_ASSERT_FALSE(pinHoldsMemory(chip, 26, false));
    TEST_ASSERT_TRUE(pinHoldsMemory(chip, 26, true));
    for(uint8_t pin = 27; pin <= 32; pin++) TEST_ASSERT_TRUE(pinHoldsMemory(chip, pin, false));
    TEST_ASSERT_FALSE(pinHoldsMemory(chip, 33, false));
  }
}

static void test_c3(void) {
  TEST_ASSERT_FALSE(pinHoldsMemory(gpio_chip_t::c3, 13, false));
  for(uint8_t pin = 14; pin <= 17; pin++) TEST_ASSERT_TRUE(pinHoldsMemory(gpio_chip_t::c3, pin, false));
  TEST_ASSERT_FALSE(pinHoldsMemory(gpio_chip_t::c3, 18, false));
}

// The pins of the board presets offered on the radio page (data-dev/js/30-somfy.js).
static void test_board_presets_stay_usable(void) {
  const uint8_t esp32[] = { 18, 5, 23, 19, 21, 22, 14, 12, 15, 4, 2, 35, 13, 16, 36, 32, 39 };
  for(uint8_t pin : esp32) TEST_ASSERT_FALSE(pinHoldsMemory(gpio_chip_t::esp32, pin, false));
  const uint8_t s3[] = { 12, 10, 11, 13, 15, 14, 7, 6, 9, 8, 3, 4 };
  for(uint8_t pin : s3) TEST_ASSERT_FALSE(pinHoldsMemory(gpio_chip_t::s3, pin, false));
  const uint8_t c3[] = { 8, 6, 10, 9, 3, 4 };
  for(uint8_t pin : c3) TEST_ASSERT_FALSE(pinHoldsMemory(gpio_chip_t::c3, pin, false));
}

int main(int, char **) {
  UNITY_BEGIN();
  RUN_TEST(test_esp32_flash_pins);
  RUN_TEST(test_esp32_psram_pins);
  RUN_TEST(test_s2_and_s3);
  RUN_TEST(test_c3);
  RUN_TEST(test_board_presets_stay_usable);
  return UNITY_END();
}
