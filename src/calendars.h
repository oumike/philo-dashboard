// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <ArduinoJson.h>

#include <string>
#include <vector>

#include "calendar.h"
#include "feeds.h"

// Calendar accounts (CalDAV, Google, Microsoft) for the calendar widget.
// Kept on the flash file system in /cal/accounts.json, never in backups and
// never sent back out: the web page only learns whether a secret is set.
// Sign-ins and calendar lists run in a background task; the page polls.
namespace calendars {

void begin();  // after scripts::begin (it mounts the file system)

// Accounts for the web page, secrets left out.
// Whether this build has Philo's own sign-in client for "google" or
// "microsoft", so accounts don't need one of their own.
bool hasBuiltIn(const std::string& kind);
void toJson(JsonArray out);
// Adds (no "id") or updates an account. Blank secrets keep the stored ones.
bool save(JsonObjectConst in, std::string& id, std::string& err);
bool remove(const std::string& id);

// Sign-in. Google: returns the address to open in a browser (url); Google's
// relay page then sends the browser to /oauth/google on `origin` (the web
// page's own, e.g. http://philo.local), which calls finishGoogleReturn.
// finishGoogle takes a pasted address instead. Microsoft: starts the device
// flow; the code to enter shows up in signInJson.
bool startSignIn(const std::string& id, const std::string& origin, std::string& url, std::string& err);
bool finishGoogle(const std::string& id, const std::string& pasted, std::string& err);
// The relay's return: the sign-in is found by its state. error is Google's.
bool finishGoogleReturn(const std::string& state, const std::string& code, const std::string& error,
                        std::string& err);
void signInJson(const std::string& id, JsonObject out);  // {state, code, url, message}

// The account's calendars. listJson says {busy} until the list (or an error)
// is in; startList asks again.
bool startList(const std::string& id, std::string& err);
void listJson(const std::string& id, JsonObject out);

// The feed for a widget: account "" reads the iCal link `url`; otherwise
// `calendar` is the id from the list ("" = the account's main calendar).
// Bodies arrive as philo::cal::eventsToJson for the window from local midnight
// today (or the first of the month) for `days` days.
feeds::Request feed(const std::string& account, const std::string& calendar, const std::string& url, int days,
                    bool fromMonthStart);

}  // namespace calendars
