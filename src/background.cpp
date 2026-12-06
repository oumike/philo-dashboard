// SPDX-License-Identifier: GPL-3.0-or-later
#include "background.h"

#include <Arduino.h>
#include <LittleFS.h>
#include <driver/jpeg_decode.h>
#include <esp_heap_caps.h>

#include <cstring>

namespace background {
namespace {

constexpr const char* kDir = "/bg";
const char* const kNames[2] = {"landscape", "portrait"};

File upFile;
int upIndex = -1;
size_t upBytes = 0;
bool upFailed = false, upGot[2] = {false, false};
jpeg_decoder_handle_t decoder = nullptr;

std::string pathOf(int i, bool fresh) { return std::string(kDir) + "/" + kNames[i] + (fresh ? ".new" : ".jpg"); }
int indexOf(const std::string& name) { return name == kNames[0] ? 0 : name == kNames[1] ? 1 : -1; }

bool readFile(const std::string& path, std::string& out) {
  File f = LittleFS.open(path.c_str(), "r");
  if (!f || f.size() > kMaxBytes) return false;
  out.resize(f.size());
  const bool ok = f.read(reinterpret_cast<uint8_t*>(&out[0]), out.size()) == out.size();
  f.close();
  return ok;
}

bool sizeOf(const std::string& jpeg, uint32_t& w, uint32_t& h) {
  jpeg_decode_picture_info_t info = {};
  if (jpeg_decoder_get_info(reinterpret_cast<const uint8_t*>(jpeg.data()), jpeg.size(), &info) != ESP_OK) return false;
  w = info.width;
  h = info.height;
  return true;
}

void clearFresh() {
  for (int i = 0; i < 2; ++i) LittleFS.remove(pathOf(i, true).c_str());
  upGot[0] = upGot[1] = false;
}

}  // namespace

bool has() { return LittleFS.exists(pathOf(0, false).c_str()) && LittleFS.exists(pathOf(1, false).c_str()); }

bool beginUpload(const std::string& name) {
  if (upFile) upFile.close();
  upIndex = indexOf(name);
  upBytes = 0;
  if (upIndex < 0) return false;
  if (!LittleFS.exists(kDir)) LittleFS.mkdir(kDir);
  upFile = LittleFS.open(pathOf(upIndex, true).c_str(), "w");
  if (!upFile) upFailed = true;
  return bool(upFile);
}

bool writeUpload(const uint8_t* data, size_t n) {
  if (!upFile || upFailed) return false;
  upBytes += n;
  if (upBytes > kMaxBytes || upFile.write(data, n) != n) {
    upFailed = true;
    upFile.close();
    return false;
  }
  return true;
}

void abortUpload() {
  if (upFile) upFile.close();
  upIndex = -1;
  clearFresh();
  upFailed = false;
}

void endFile() {
  if (upFile) upFile.close();
  if (upIndex >= 0 && !upFailed) upGot[upIndex] = true;
  upIndex = -1;
}

bool finishUpload(std::string& err) {
  if (upFile) upFile.close();
  upIndex = -1;
  const bool failed = upFailed;
  upFailed = false;
  if (failed || !upGot[0] || !upGot[1]) {
    err = failed ? "Couldn't store the picture (too big, or the flash is full)" : "Send both a landscape and a portrait picture";
    clearFresh();
    return false;
  }
  const uint32_t want[2][2] = {{1280, 720}, {720, 1280}};
  for (int i = 0; i < 2; ++i) {
    std::string jpeg;
    uint32_t w = 0, h = 0;
    if (!readFile(pathOf(i, true), jpeg) || !sizeOf(jpeg, w, h) || w != want[i][0] || h != want[i][1]) {
      err = std::string("The ") + kNames[i] + " picture must be a " + std::to_string(want[i][0]) + "x" +
            std::to_string(want[i][1]) + " baseline JPEG";
      clearFresh();
      return false;
    }
  }
  for (int i = 0; i < 2; ++i) {
    LittleFS.remove(pathOf(i, false).c_str());
    LittleFS.rename(pathOf(i, true).c_str(), pathOf(i, false).c_str());
  }
  upGot[0] = upGot[1] = false;
  return true;
}

void remove() {
  for (int i = 0; i < 2; ++i) LittleFS.remove(pathOf(i, false).c_str());
}

bool read(bool portrait, std::string& out) { return readFile(pathOf(portrait ? 1 : 0, false), out); }

uint16_t* decode(int w, int h) {
  const bool portrait = h > w;
  std::string jpeg;
  uint32_t pw = 0, ph = 0;
  if (!read(portrait, jpeg)) return nullptr;
  if (!sizeOf(jpeg, pw, ph) || int(pw) != w || int(ph) != h) {
    Serial.printf("[bg] stored picture is %lux%lu, the screen %dx%d\n", (unsigned long)pw, (unsigned long)ph, w, h);
    return nullptr;
  }
  if (!decoder) {
    jpeg_decode_engine_cfg_t ecfg = {};
    ecfg.timeout_ms = 1000;
    if (jpeg_new_decoder_engine(&ecfg, &decoder) != ESP_OK) {
      Serial.println("[bg] no JPEG decoder");
      decoder = nullptr;
      return nullptr;
    }
  }
  jpeg_decode_memory_alloc_cfg_t inCfg = {JPEG_DEC_ALLOC_INPUT_BUFFER}, outCfg = {JPEG_DEC_ALLOC_OUTPUT_BUFFER};
  size_t inSize = 0, outSize = 0;
  auto* in = static_cast<uint8_t*>(jpeg_alloc_decoder_mem(jpeg.size(), &inCfg, &inSize));
  auto* out = static_cast<uint8_t*>(jpeg_alloc_decoder_mem(size_t(w) * h * 2, &outCfg, &outSize));
  if (!in || !out) {
    Serial.println("[bg] no memory to decode the picture");
    heap_caps_free(in);
    heap_caps_free(out);
    return nullptr;
  }
  const uint32_t len = jpeg.size();
  std::memcpy(in, jpeg.data(), len);
  jpeg.clear();
  jpeg.shrink_to_fit();
  jpeg_decode_cfg_t dcfg = {};
  dcfg.output_format = JPEG_DECODE_OUT_FORMAT_RGB565;
  dcfg.rgb_order = JPEG_DEC_RGB_ELEMENT_ORDER_BGR;
  dcfg.conv_std = JPEG_YUV_RGB_CONV_STD_BT601;
  uint32_t got = 0;
  const esp_err_t e = jpeg_decoder_process(decoder, &dcfg, in, len, out, outSize, &got);
  heap_caps_free(in);
  if (e != ESP_OK || got < size_t(w) * h * 2) {
    Serial.printf("[bg] decode failed (%s)\n", esp_err_to_name(e));
    heap_caps_free(out);
    return nullptr;
  }
  return reinterpret_cast<uint16_t*>(out);
}

}  // namespace background
