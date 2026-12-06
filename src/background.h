// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

// An uploaded background picture: two baseline JPEGs cropped by the browser,
// one 1280x720 for landscape and one 720x1280 for portrait, kept on the
// flash file system (scripts::begin mounts it). Not in backups.
namespace background {

constexpr size_t kMaxBytes = 1024 * 1024;  // per picture

bool has();
// One request uploads both: for each file beginUpload, writeUpload...,
// endFile; then finishUpload checks them and swaps them in (abortUpload drops
// them). Names are "landscape" and "portrait".
bool beginUpload(const std::string& name);
bool writeUpload(const uint8_t* data, size_t n);
void endFile();
void abortUpload();
bool finishUpload(std::string& err);
void remove();
bool read(bool portrait, std::string& out);  // the stored JPEG

// Decodes the picture for w x h into newly allocated RGB565 pixels (free
// with heap_caps_free). Null without a matching picture or on failure.
uint16_t* decode(int w, int h);

}  // namespace background
