#include <Arduino.h>
#include <Adafruit_TinyUSB.h> // core links Serial through TinyUSB
#ifdef PIN_QSPI_SCK
#include <nrfx_qspi.h>
#endif

// Wipes ExtraFS (0xD4000) and InternalFS (0xED000) up to the bootloader at 0xF4000, plus the
// external QSPI flash on boards that wire one, then reboots into the UF2 drive.
// The SoftDevice is never enabled, so NVMC is driven directly.
// Flash power-enable pins (X1, ThinkNode M6) are raised by the variant's initVariant().

#ifdef PIN_QSPI_SCK
static void eraseQspi() {
  nrfx_qspi_config_t cfg = {}; // same conservative settings as CustomLFS_QSPIFlash::begin()
  cfg.pins.sck_pin = g_ADigitalPinMap[PIN_QSPI_SCK];
  cfg.pins.csn_pin = g_ADigitalPinMap[PIN_QSPI_CS];
  cfg.pins.io0_pin = g_ADigitalPinMap[PIN_QSPI_IO0];
  cfg.pins.io1_pin = g_ADigitalPinMap[PIN_QSPI_IO1];
  cfg.pins.io2_pin = g_ADigitalPinMap[PIN_QSPI_IO2];
  cfg.pins.io3_pin = g_ADigitalPinMap[PIN_QSPI_IO3];
  cfg.prot_if.readoc = NRF_QSPI_READOC_FASTREAD; // single-line: works on every chip, quad mode not needed
  cfg.prot_if.writeoc = NRF_QSPI_WRITEOC_PP;
  cfg.prot_if.addrmode = NRF_QSPI_ADDRMODE_24BIT;
  cfg.phy_if.sck_freq = NRF_QSPI_FREQ_32MDIV2;
  cfg.phy_if.spi_mode = NRF_QSPI_MODE_0;
  cfg.irq_priority = 7;
  if (nrfx_qspi_init(&cfg, NULL, NULL) != NRFX_SUCCESS) return; // no handler = blocking calls
  nrfx_qspi_cinstr_quick_send(0xAB, NRF_QSPI_CINSTR_LEN_1B, NULL); // wake from deep power-down
  delayMicroseconds(50);
  // Some boards define QSPI pins without fitting a chip: skip them instead of waiting out the timeout.
  uint8_t jedec[3] = {};
  nrf_qspi_cinstr_conf_t id = {0x9F, NRF_QSPI_CINSTR_LEN_4B, true, true, false, false};
  bool chip = nrfx_qspi_cinstr_xfer(&id, NULL, jedec) == NRFX_SUCCESS && jedec[0] != 0x00 && jedec[0] != 0xFF;
  if (chip && nrfx_qspi_chip_erase() == NRFX_SUCCESS) {
    // Chip erase takes seconds to a minute; cap the wait in case no chip answers.
    for (uint32_t t0 = millis(); nrfx_qspi_mem_busy_check() == NRFX_ERROR_BUSY && millis() - t0 < 120000;) delay(10);
  }
  nrfx_qspi_uninit();
}
#endif

void setup() {
  for (uint32_t addr = 0xD4000; addr < 0xF4000; addr += 4096) {
    NRF_NVMC->CONFIG = NVMC_CONFIG_WEN_Een;
    while (!NRF_NVMC->READY) {}
    NRF_NVMC->ERASEPAGE = addr;
    while (!NRF_NVMC->READY) {}
  }
  NRF_NVMC->CONFIG = NVMC_CONFIG_WEN_Ren;
#ifdef PIN_QSPI_SCK
  eraseQspi();
#endif
  enterUf2Dfu();
}

void loop() {}
