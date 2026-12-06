// SPDX-License-Identifier: GPL-3.0-or-later
// Bring-up, restart and SD as monster-cyberspace's board_tab5.cpp and
// peripherals_tab5.cpp, which are checked on hardware.
#include "board.h"

#include <Arduino.h>
#include <FS.h>
#include <Wire.h>
#include <driver/sdmmc_host.h>
#include <esp32-hal-hosted.h>
// ldoSdmmc*() are esp32-hal-ldo internals, written against Arduino-ESP32
// core 3.3.12; recheck them when it changes.
#include <esp32-hal-ldo.h>
#include <esp_system.h>
#include <esp_vfs_fat.h>
#include <hal/wdt_hal.h>
#include <sd_pwr_ctrl_by_on_chip_ldo.h>
#include <sdmmc_cmd.h>
#include <vfs_api.h>

#include "hal/tab5/imu_tab5.h"
#include "hal/tab5/io_tab5.h"
#include "hal/tab5/panel_tab5.h"
#include "hal/tab5/pins_tab5.h"
#include "hal/tab5/touch_tab5.h"

namespace board {
namespace {

using namespace tab5;

bool imuFound = false;

// A shutdown handler turns every software restart into a full system reset
// through the RTC watchdog: a CPU reset leaves the MIPI-DSI host half set up.
constexpr uint32_t kFullRestartMagic = 0x54423552u;  // "TB5R"
RTC_NOINIT_ATTR uint32_t fullRestartMarker;

void fullRestart() {
  fullRestartMarker = kFullRestartMagic;
  wdt_hal_context_t rwdt = RWDT_HAL_CONTEXT_DEFAULT();
  wdt_hal_write_protect_disable(&rwdt);
  wdt_hal_config_stage(&rwdt, WDT_STAGE0, 20000, WDT_STAGE_ACTION_RESET_SYSTEM);
  wdt_hal_enable(&rwdt);
  wdt_hal_write_protect_enable(&rwdt);
  while (true) {
  }
}

// The C6 off and on, so it starts fresh with the host; ESP-Hosted gets the
// Tab5's SDIO pins before WiFi starts.
void wifiCoprocessor() {
  io::set(EXP2_ADDR, EXP2_C6_POWER, false);
  delay(100);
  io::set(EXP2_ADDR, EXP2_C6_POWER, true);
  delay(100);
  if (!hostedSetPins(SDIO_CLK, SDIO_CMD, SDIO_D0, SDIO_D1, SDIO_D2, SDIO_D3, SDIO_RST))
    Serial.println("[tab5] hosted pins refused");
}

// ---- SD -----------------------------------------------------------------------

// Mounted through ESP-IDF rather than SD_MMC: the generic esp32p4 variant
// names GPIO45 the SD power pin, and SD_MMC leaves the slot's pull-ups off.
constexpr const char* kMountPoint = "/sdcard";

class SdFs : public fs::FS {
 public:
  SdFs() : FS(fs::FSImplPtr(new VFSImpl())) {}
  void mountpoint(const char* path) { _impl->mountpoint(path); }
};

SdFs sdFs;
sdmmc_card_t* card = nullptr;

void releaseLdo(sd_pwr_ctrl_handle_t pwr) {
  sd_pwr_ctrl_del_on_chip_ldo(pwr);
  ldoSdmmcDriverDetached(SD_LDO_CHAN);
}

bool sdTryMount(int khz) {
  sdmmc_host_t host = SDMMC_HOST_DEFAULT();
  host.slot = SDMMC_HOST_SLOT_0;
  host.flags = SDMMC_HOST_FLAG_4BIT;
  host.max_freq_khz = khz;
  // Slot 0 is IO_MUX only; 0, not GPIO_NUM_NC, marks a pin unset.
  sdmmc_slot_config_t slot = SDMMC_SLOT_CONFIG_DEFAULT();
  slot.clk = slot.cmd = slot.d0 = slot.d1 = slot.d2 = slot.d3 = GPIO_NUM_0;
  slot.d4 = slot.d5 = slot.d6 = slot.d7 = GPIO_NUM_0;
  slot.cd = SDMMC_SLOT_NO_CD;
  slot.wp = SDMMC_SLOT_NO_WP;
  slot.width = 4;
  slot.flags = SDMMC_SLOT_FLAG_INTERNAL_PULLUP;

  sd_pwr_ctrl_ldo_config_t ldoCfg = {};
  ldoCfg.ldo_chan_id = SD_LDO_CHAN;
  sd_pwr_ctrl_handle_t pwr = nullptr;
  ldoSdmmcPrepareAcquire(SD_LDO_CHAN);
  esp_err_t e = sd_pwr_ctrl_new_on_chip_ldo(&ldoCfg, &pwr);
  if (e != ESP_OK) {
    Serial.printf("[sd] power LDO %d: %s\n", SD_LDO_CHAN, esp_err_to_name(e));
    ldoSdmmcDriverCreateFailed(SD_LDO_CHAN);
    return false;
  }
  ldoSdmmcDriverAttached(SD_LDO_CHAN);
  host.pwr_ctrl_handle = pwr;

  esp_vfs_fat_sdmmc_mount_config_t mountCfg = {};
  mountCfg.format_if_mount_failed = false;
  mountCfg.max_files = 5;
  e = esp_vfs_fat_sdmmc_mount(kMountPoint, &host, &slot, &mountCfg, &card);
  if (e != ESP_OK) {
    Serial.printf("[sd] mount at %d kHz: %s\n", khz, esp_err_to_name(e));
    card = nullptr;
    releaseLdo(pwr);
    return false;
  }
  sdFs.mountpoint(kMountPoint);
  Serial.printf("[sd] mounted %s, %llu MB, %d kHz\n", card->cid.name,
                (unsigned long long)card->csd.capacity * card->csd.sector_size / (1024 * 1024), card->real_freq_khz);
  return true;
}

}  // namespace

const char* name() { return "Tab5"; }

void begin() {
  if (fullRestartMarker == kFullRestartMagic && esp_reset_reason() == ESP_RST_WDT)
    Serial.println("[tab5] restarted (full reset)");
  fullRestartMarker = 0;
  esp_register_shutdown_handler(fullRestart);

  Wire.begin(I2C_SDA, I2C_SCL, I2C_HZ);
  Wire.setTimeOut(20);  // touch is polled every frame: a stuck read must not stall the UI
  io::begin();
  const panel::Kind kind = touch::detect();
  wifiCoprocessor();
  if (!panel::begin(kind)) Serial.println("[tab5] no panel");
  touch::start();
  imuFound = imu::begin();
  // Probe once before ESP-Hosted claims the shared SDMMC host; logs the card.
  if (sdMount()) sdUnmount();
}

uint16_t* frame() { return panel::frame(); }
void flushRows(int y0, int y1) { panel::flush(y0, y1); }
void backlight(uint8_t level) { panel::backlight(level); }

bool readTouch(int16_t& x, int16_t& y) {
  int16_t rx, ry;
  if (!touch::read(rx, ry)) return false;
  x = int16_t(constrain(rx, 0, kNativeW - 1));
  y = int16_t(constrain(ry, 0, kNativeH - 1));
  return true;
}

bool hasTilt() { return imuFound; }

bool readTilt(float& gx, float& gy, float& gz) {
  int16_t raw[3];
  if (!imuFound || !imu::read(raw)) return false;
  gx = float(IMU_SX * raw[IMU_AX]);
  gy = float(IMU_SY * raw[IMU_AY]);
  gz = float(IMU_SZ * raw[2]);
  return true;
}

// A slower clock is tried for cards that won't start at the first.
fs::FS* sdMount() {
  if (card) return &sdFs;
  for (int khz : {SDMMC_FREQ_DEFAULT, 5000}) {
    if (sdTryMount(khz)) return &sdFs;
  }
  return nullptr;
}

void sdUnmount() {
  if (!card) return;
  sd_pwr_ctrl_handle_t pwr = card->host.pwr_ctrl_handle;
  esp_vfs_fat_sdcard_unmount(kMountPoint, card);
  card = nullptr;
  sdFs.mountpoint(nullptr);
  if (pwr) releaseLdo(pwr);
}

void restart() { esp_restart(); }

}  // namespace board
