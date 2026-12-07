// SPDX-License-Identifier: GPL-3.0-or-later
// moshi-hook: the coding agents on one of the user's machines, and what they
// are waiting on. Tap for the details, and to approve, deny or answer.
#include <algorithm>
#include <array>
#include <ctime>
#include <memory>

#include "moshi.h"
#include "widgets/widget.h"

namespace {

using namespace widgets;
using namespace ui;
namespace pm = philo::moshi;

lv_color_t stateColor(pm::State s) {
  switch (s) {
    case pm::State::Blocked: return color::warn();
    case pm::State::Working: return color::accent();
    case pm::State::Done: return color::good();
    default: return color::dim();
  }
}

lv_color_t statusColor(moshi::Status s) {
  switch (s) {
    case moshi::Status::Online: return color::good();
    case moshi::Status::Connecting:
    case moshi::Status::NoHost: return color::dim();
    case moshi::Status::HostKeyChanged: return color::bad();
    default: return color::warn();
  }
}

// What to do about a link that isn't up, for the card and the sheet.
std::string statusMessage(const moshi::Snapshot& s) {
  switch (s.status) {
    case moshi::Status::NoHost: return "Pick a host in this widget's options (hosts are set up in the web config).";
    case moshi::Status::Connecting: return "Connecting...";
    case moshi::Status::Online: return "";
    case moshi::Status::Waiting: return "Offline" + (s.detail.empty() ? std::string() : ": " + s.detail);
    case moshi::Status::HostKeyUnknown: return "New host: tap to check and trust its key.";
    case moshi::Status::HostKeyChanged:
      return "The host's key changed! If that's expected, forget the old one in the web config.";
    case moshi::Status::AuthRefused:
      return "The host doesn't accept this device's key yet. Add it from the web config.";
    case moshi::Status::Incompatible: return "Update moshi-hook: " + s.detail;
  }
  return "";
}

std::string agentName(const pm::Agent& a, bool withWorkspace) {
  std::string t = pm::ascii(a.title.empty() ? a.tab : a.title);
  if (t.empty()) t = a.kind;
  return withWorkspace && !a.workspace.empty() ? pm::ascii(a.workspace) + ": " + t : t;
}

std::string age(const pm::Agent& a) {
  const time_t now = time(nullptr);
  if (a.changedAt <= 0 || now < 1700000000) return "";
  const long s = std::max(0L, long(now - time_t(a.changedAt)));
  char buf[16];
  if (s < 60) snprintf(buf, sizeof buf, "now");
  else if (s < 3600) snprintf(buf, sizeof buf, "%ldm", s / 60);
  else if (s < 86400) snprintf(buf, sizeof buf, "%ldh", s / 3600);
  else snprintf(buf, sizeof buf, "%ldd", s / 86400);
  return buf;
}

const pm::Agent* watchedAgent(const moshi::Snapshot& s) {
  for (const pm::Agent& a : s.agents)
    if (a.id == s.watched) return &a;
  return nullptr;
}

// One line on what the watched agent wants.
std::string requestLine(const moshi::Snapshot& s) {
  const pm::Card* c = s.card.get();
  if (!s.pending || !c) return "";
  std::string what;
  if (c->oversized()) {
    what = "a request too big to show";
  } else {
    switch (c->kind()) {
      case pm::Card::Kind::Approval:
        what = std::string(*c->toolName() ? c->toolName() : "Approve") + ": " +
               (*c->approvalTitle() ? c->approvalTitle() : c->approvalMessage());
        break;
      case pm::Card::Kind::Plan: what = std::string("plan: ") + c->menuTitle(); break;
      case pm::Card::Kind::Question: what = c->questionText(0); break;
      case pm::Card::Kind::Menu: what = c->menuTitle(); break;
      case pm::Card::Kind::None: return "";
    }
  }
  const pm::Agent* a = watchedAgent(s);
  std::string line = (a ? agentName(*a, false) + " - " : std::string()) + what;
  for (char& ch : line)
    if (ch == '\n') ch = ' ';
  return pm::ascii(line);
}

std::string usageLine(const moshi::Snapshot& s) {
  std::string out;
  for (const pm::UsageAccount& a : s.usage) {
    if (a.windows.empty()) continue;
    if (!out.empty()) out += "   ";
    out += pm::ascii(a.agent) + " ";
    for (size_t i = 0; i < a.windows.size(); i++) {
      if (i) out += ", ";
      out += pm::ascii(a.windows[i].label) + " " + std::to_string(a.windows[i].used) + "%";
    }
  }
  return out;
}

lv_obj_t* dot(lv_obj_t* parent, int size) {
  lv_obj_t* d = box(parent);
  lv_obj_set_size(d, size, size);
  lv_obj_set_style_radius(d, LV_RADIUS_CIRCLE, 0);
  lv_obj_set_style_bg_opa(d, LV_OPA_COVER, 0);
  return d;
}

lv_obj_t* wrapped(lv_obj_t* parent, const lv_font_t* f, lv_color_t col, const std::string& text) {
  lv_obj_t* l = label(parent, f, col, text.c_str());
  lv_obj_set_width(l, LV_PCT(100));
  lv_label_set_long_mode(l, LV_LABEL_LONG_MODE_WRAP);
  return l;
}

std::string clipped(const char* s, size_t max) {
  std::string t = pm::ascii(s ? s : "");
  if (t.size() > max) t = t.substr(0, max) + "...";
  return t;
}

// ---- the sheet -----------------------------------------------------------------

struct Sheet {
  std::string host;
  moshi::Snapshot snap;
  lv_obj_t* body = nullptr;
  std::string focus;          // "" = automatic
  std::string choicesKey;     // the request the choices are for
  std::vector<int> choices;   // per question, -1 = none yet
  std::string note;           // the last answer's outcome, or why it wasn't sent
  uint32_t resultSeq = 0;
};
using SheetPtr = std::shared_ptr<Sheet>;

void rebuild(const SheetPtr& sh);

lv_obj_t* section(lv_obj_t* body, const char* title) {
  lv_obj_t* l = label(body, &lv_font_montserrat_20, color::dim(), title);
  lv_obj_set_style_pad_top(l, 10, 0);
  return l;
}

void send(const SheetPtr& sh, bool approve, std::vector<int> choices) {
  if (!sh->body) return;
  std::string err;
  const pm::Card* c = sh->snap.card.get();
  if (!c || !moshi::answer(sh->host, c->key(), approve, choices, err)) sh->note = "Not sent: " + err;
  else sh->note.clear();
  sh->snap.sending = sh->note.empty();
  rebuild(sh);
}

void buildRequest(const SheetPtr& sh, lv_obj_t* body) {
  const moshi::Snapshot& s = sh->snap;
  const pm::Card* c = s.card.get();
  const pm::Agent* a = watchedAgent(s);
  if (!a) {
    wrapped(body, &lv_font_montserrat_24, color::dim(), "No agent is waiting on you.");
    return;
  }
  lv_obj_t* who = wrapped(body, &lv_font_montserrat_28, color::text(), agentName(*a, true));
  lv_label_set_long_mode(who, LV_LABEL_LONG_MODE_DOTS);
  if (!s.pending || !c) {
    const bool waiting = a->state == pm::State::Blocked;
    wrapped(body, &lv_font_montserrat_24, color::dim(),
            waiting ? (c ? "Waiting on something to answer in the terminal." : "Loading its request...")
                    : std::string("Nothing to answer: it is ") + pm::stateName(a->state) + ".");
    return;
  }
  std::string why;
  const bool answerable = c->answerable(&why);
  const auto kind = c->kind();
  if (kind == pm::Card::Kind::Approval) {
    std::string head = clipped(c->toolName(), 40);
    if (*c->approvalTitle()) head += (head.empty() ? "" : ": ") + clipped(c->approvalTitle(), 200);
    wrapped(body, &lv_font_montserrat_24, color::warn(), head.empty() ? "Approve?" : head);
    if (*c->approvalMessage()) wrapped(body, &lv_font_montserrat_20, color::text(), clipped(c->approvalMessage(), 1200));
  } else if (kind == pm::Card::Kind::Plan || kind == pm::Card::Kind::Menu) {
    wrapped(body, &lv_font_montserrat_24, color::warn(), clipped(*c->menuTitle() ? c->menuTitle() : "Plan", 200));
    if (*c->plan()) wrapped(body, &lv_font_montserrat_20, color::text(), clipped(c->plan(), 2500));
  } else if (c->oversized()) {
    wrapped(body, &lv_font_montserrat_24, color::warn(), "A request too big to show here.");
  }

  if (!answerable) {
    wrapped(body, &lv_font_montserrat_24, color::dim(), why);
    return;
  }
  if (s.sending) {
    wrapped(body, &lv_font_montserrat_24, color::dim(), "Sending...");
    return;
  }
  if (kind == pm::Card::Kind::Approval) {
    lv_obj_t* r = row(body, 16);
    lv_obj_set_flex_align(r, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    button(r, "Approve", [sh] { send(sh, true, {}); }, color::good());
    button(r, "Deny", [sh] { send(sh, false, {}); }, color::bad());
    return;
  }
  // Plans and questions: pick an option per question. One question sends at
  // once; several wait for Send.
  const size_t n = c->questionCount();
  if (sh->choicesKey != c->key()) {
    sh->choicesKey = c->key();
    sh->choices.assign(n, -1);
  }
  for (size_t q = 0; q < n; q++) {
    if (kind == pm::Card::Kind::Question) {
      std::string head = clipped(c->questionHeader(q), 40);
      if (!head.empty()) head += ": ";
      wrapped(body, &lv_font_montserrat_24, color::warn(), head + clipped(c->questionText(q), 400));
    }
    for (size_t i = 0; i < c->optionCount(q); i++) {
      std::string text = clipped(c->optionLabel(q, i), 120);
      if (*c->optionDescription(q, i)) text += "\n" + clipped(c->optionDescription(q, i), 200);
      const bool picked = sh->choices[q] == int(i);
      lv_obj_t* b = button(
          body, "",
          [sh, q, i, n] {
            if (n == 1) {
              send(sh, true, {int(i)});
              return;
            }
            sh->choices[q] = int(i);
            rebuild(sh);
          },
          picked ? color::accent() : color::raised());
      lv_obj_set_width(b, LV_PCT(100));
      lv_obj_t* l = lv_obj_get_child(b, 0);
      lv_label_set_text(l, text.c_str());
      lv_obj_set_width(l, LV_PCT(100));
      lv_label_set_long_mode(l, LV_LABEL_LONG_MODE_WRAP);
      lv_obj_set_style_text_font(l, &lv_font_montserrat_20, 0);
      lv_obj_set_style_pad_ver(b, 12, 0);
    }
  }
  if (n > 1) {
    const bool all = std::find(sh->choices.begin(), sh->choices.end(), -1) == sh->choices.end();
    lv_obj_t* b = button(body, "Send", [sh] { send(sh, true, sh->choices); }, color::good());
    if (!all) lv_obj_add_state(b, LV_STATE_DISABLED);
  }
}

void buildAgents(const SheetPtr& sh, lv_obj_t* body) {
  const moshi::Snapshot& s = sh->snap;
  lv_obj_t* head = row(body);
  label(head, &lv_font_montserrat_20, color::dim(),
        (std::to_string(s.agents.size()) + " agents in " + std::to_string(s.workspaces) + " workspaces").c_str());
  if (!sh->focus.empty())
    button(head, "Auto", [sh] {
      sh->focus.clear();
      moshi::focus(sh->host, "");
      rebuild(sh);
    });
  for (const pm::Agent& a : s.agents) {
    lv_obj_t* r = lv_obj_create(body);
    lv_obj_remove_style_all(r);
    lv_obj_set_size(r, LV_PCT(100), LV_SIZE_CONTENT);
    lv_obj_set_style_pad_all(r, 12, 0);
    lv_obj_set_style_radius(r, 14, 0);
    lv_obj_set_style_bg_color(r, color::raised(), 0);
    lv_obj_set_style_bg_opa(r, a.id == s.watched ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
    lv_obj_set_style_bg_opa(r, LV_OPA_50, LV_STATE_PRESSED);
    lv_obj_set_flex_flow(r, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(r, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(r, 12, 0);
    lv_obj_remove_flag(r, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(r, LV_OBJ_FLAG_SCROLL_CHAIN_VER);
    lv_obj_set_style_bg_color(dot(r, 14), stateColor(a.state), 0);
    lv_obj_t* name = label(r, &lv_font_montserrat_24, color::text(), agentName(a, true).c_str());
    lv_obj_set_flex_grow(name, 1);
    lv_label_set_long_mode(name, LV_LABEL_LONG_MODE_DOTS);
    std::string right = pm::stateName(a.state);
    if (!age(a).empty()) right += "  " + age(a);
    label(r, &lv_font_montserrat_20, stateColor(a.state), right.c_str());
    const std::string id = a.id;
    lv_obj_add_flag(r, LV_OBJ_FLAG_CLICKABLE);
    auto* fn = new std::function<void()>([sh, id] {
      if (!sh->body) return;
      sh->focus = id;
      moshi::focus(sh->host, id);
      rebuild(sh);
    });
    lv_obj_add_event_cb(
        r, [](lv_event_t* e) { later(*static_cast<std::function<void()>*>(lv_event_get_user_data(e))); },
        LV_EVENT_SHORT_CLICKED, fn);
    onDelete(r, [fn] { delete fn; });
  }
}

// Button and row taps run deferred, so the sheet may be gone by then.
void rebuild(const SheetPtr& sh) {
  lv_obj_t* body = sh->body;
  if (!body) return;
  const int32_t y = lv_obj_get_scroll_y(body);
  lv_obj_clean(body);
  const moshi::Snapshot& s = sh->snap;
  setSheetTitle(s.name.empty() ? "moshi-hook" : pm::ascii(s.name));

  if (s.status != moshi::Status::Online) {
    lv_obj_t* st = wrapped(body, &lv_font_montserrat_28, statusColor(s.status), moshi::statusText(s.status));
    (void)st;
    wrapped(body, &lv_font_montserrat_24, color::text(), statusMessage(s));
    if (s.status == moshi::Status::HostKeyUnknown && !s.seenKey.empty()) {
      wrapped(body, &lv_font_montserrat_20, color::dim(),
              "Its key: " + s.seenKey + "\nCompare it with `ssh-keygen -lf /etc/ssh/ssh_host_ed25519_key.pub` "
              "on the host before trusting it.");
      const std::string host = sh->host;
      button(body, "Trust this key", [sh, host] {
        std::string err;
        if (!moshi::trust(host, err)) sh->note = err;
        rebuild(sh);
      }, color::good());
    } else if (s.status == moshi::Status::Waiting || s.status == moshi::Status::AuthRefused ||
               s.status == moshi::Status::Incompatible) {
      const std::string host = sh->host;
      button(body, "Try again now", [host] { moshi::retry(host); });
    }
  } else {
    section(body, "NEEDS YOU");
    buildRequest(sh, body);
    if (!sh->note.empty()) wrapped(body, &lv_font_montserrat_24, color::dim(), sh->note);
    section(body, "AGENTS");
    buildAgents(sh, body);
    const std::string u = usageLine(s);
    if (!u.empty()) {
      section(body, "USAGE");
      for (const pm::UsageAccount& a : s.usage) {
        std::string line = pm::ascii(a.agent);
        if (!a.label.empty()) line += " (" + pm::ascii(a.label) + ")";
        for (const pm::UsageWindow& w : a.windows) line += "   " + pm::ascii(w.label) + " " + std::to_string(w.used) + "%";
        wrapped(body, &lv_font_montserrat_20, color::text(), line);
      }
    }
    if (!s.version.empty())
      wrapped(body, &lv_font_montserrat_16, color::dim(), "moshi-hook " + pm::ascii(s.version));
  }
  lv_obj_update_layout(body);
  lv_obj_scroll_to_y(body, y, LV_ANIM_OFF);
}

void openDetails(const std::string& host) {
  auto sh = std::make_shared<Sheet>();
  sh->host = host;
  sh->snap.rev = UINT32_MAX;
  moshi::view(host, sh->snap);
  sh->resultSeq = sh->snap.resultSeq;
  openSheet(sh->snap.name.empty() ? "moshi-hook" : pm::ascii(sh->snap.name), [sh](lv_obj_t* body) -> SheetTick {
    sh->body = body;
    // Back to automatic watching once the sheet goes.
    onDelete(body, [sh] {
      sh->body = nullptr;
      moshi::focus(sh->host, "");
    });
    rebuild(sh);
    return [sh] {
      if (!moshi::view(sh->host, sh->snap)) return;
      if (sh->snap.resultSeq != sh->resultSeq) {
        sh->resultSeq = sh->snap.resultSeq;
        sh->note = sh->snap.result;
      }
      rebuild(sh);
    };
  });
}

// ---- the card ------------------------------------------------------------------

Tick moshiWidget(lv_obj_t* card, const Ctx& c) {
  const std::string host = c.str("host");
  column(card, c.small() ? 6 : 8);

  lv_obj_t* top = row(card, 10);
  lv_obj_t* title = label(top, titleFont(c), color::dim(), "moshi-hook");
  lv_obj_set_flex_grow(title, 1);
  lv_label_set_long_mode(title, LV_LABEL_LONG_MODE_DOTS);
  lv_obj_t* statusDot = dot(top, 12);

  // Not online: what to do about it.
  lv_obj_t* message = wrapped(card, c.small() ? &lv_font_montserrat_20 : &lv_font_montserrat_24, color::text(), "");

  // Online, eighth: the one number that matters, and the rest below it.
  lv_obj_t* big = nullptr;
  lv_obj_t* bigCaption = nullptr;
  lv_obj_t* counts[3] = {};
  lv_obj_t* needs = nullptr;
  lv_obj_t* list = nullptr;
  lv_obj_t* usage = nullptr;
  std::vector<std::array<lv_obj_t*, 3>> rows;  // dot, name, age
  const lv_font_t* rowFont = c.big() ? &lv_font_montserrat_24 : &lv_font_montserrat_20;

  if (c.small()) {
    big = label(card, &philo_num_96, color::text(), "");
    bigCaption = label(card, &lv_font_montserrat_24, color::text(), "");
    counts[0] = wrapped(card, &lv_font_montserrat_20, color::dim(), "");
  } else {
    lv_obj_t* r = row(card, 18);
    lv_obj_set_flex_align(r, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    const lv_font_t* f = c.big() ? &lv_font_montserrat_28 : &lv_font_montserrat_24;
    counts[0] = label(r, f, color::warn(), "");
    counts[1] = label(r, f, color::accent(), "");
    counts[2] = label(r, f, color::good(), "");
    needs = label(card, rowFont, color::warn(), "");
    lv_obj_set_width(needs, LV_PCT(100));
    lv_label_set_long_mode(needs, c.big() ? LV_LABEL_LONG_MODE_WRAP : LV_LABEL_LONG_MODE_DOTS);
    if (c.big()) lv_obj_set_style_max_height(needs, lv_font_get_line_height(rowFont) * 2 + 4, 0);

    list = box(card);
    lv_obj_set_width(list, LV_PCT(100));
    lv_obj_set_flex_grow(list, 1);
    lv_obj_set_flex_flow(list, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(list, 6, 0);
    const int lineH = lv_font_get_line_height(rowFont) + 6;
    const int used = lv_font_get_line_height(titleFont(c)) + lv_font_get_line_height(f) +
                     lv_font_get_line_height(rowFont) * (c.big() ? 3 : 2) + 5 * 8;
    const int n = std::max(0, (c.h - used) / lineH);
    for (int i = 0; i < n; i++) {
      lv_obj_t* r2 = row(list, 10);
      lv_obj_t* d = dot(r2, 12);
      lv_obj_t* name = label(r2, rowFont, color::text(), "");
      lv_obj_set_flex_grow(name, 1);
      lv_label_set_long_mode(name, LV_LABEL_LONG_MODE_DOTS);
      lv_obj_t* a = label(r2, &lv_font_montserrat_20, color::dim(), "");
      rows.push_back({d, name, a});
    }
    usage = label(card, &lv_font_montserrat_20, color::dim(), "");
    lv_obj_set_width(usage, LV_PCT(100));
    lv_label_set_long_mode(usage, LV_LABEL_LONG_MODE_DOTS);
  }

  onTap(card, [host] { openDetails(host); });

  const bool small = c.small(), bigCard = c.big();
  auto snap = std::make_shared<moshi::Snapshot>();
  snap->rev = UINT32_MAX;
  uint32_t lastMinute = 0;
  return [=]() mutable {
    // The ages move on even when nothing else does.
    const uint32_t minute = uint32_t(time(nullptr) / 60);
    if (!moshi::view(host, *snap) && minute == lastMinute) return;
    lastMinute = minute;
    const moshi::Snapshot& s = *snap;
    lv_label_set_text(title, s.name.empty() ? "moshi-hook" : pm::ascii(s.name).c_str());
    lv_obj_set_style_bg_color(statusDot, statusColor(s.status), 0);

    const bool online = s.status == moshi::Status::Online && s.loaded;
    std::string msg = s.status == moshi::Status::Online && !s.loaded ? "Loading..." : statusMessage(s);
    lv_label_set_text(message, msg.c_str());
    if (online) lv_obj_add_flag(message, LV_OBJ_FLAG_HIDDEN);
    else lv_obj_remove_flag(message, LV_OBJ_FLAG_HIDDEN);

    auto show = [&](lv_obj_t* o, bool on) {
      if (!o) return;
      if (on) lv_obj_remove_flag(o, LV_OBJ_FLAG_HIDDEN);
      else lv_obj_add_flag(o, LV_OBJ_FLAG_HIDDEN);
    };
    const int blocked = s.loaded ? std::count_if(s.agents.begin(), s.agents.end(),
                                                 [](const pm::Agent& a) { return a.state == pm::State::Blocked; })
                                 : 0;
    const int working = std::count_if(s.agents.begin(), s.agents.end(),
                                      [](const pm::Agent& a) { return a.state == pm::State::Working; });
    const int done = std::count_if(s.agents.begin(), s.agents.end(),
                                   [](const pm::Agent& a) { return a.state == pm::State::Done; });

    if (small) {
      show(big, online);
      show(bigCaption, online);
      show(counts[0], online);
      if (!online) return;
      const int n = blocked ? blocked : working ? working : int(s.agents.size());
      lv_label_set_text_fmt(big, "%d", n);
      lv_obj_set_style_text_color(big, blocked ? color::warn() : working ? color::accent() : color::good(), 0);
      lv_label_set_text(bigCaption, blocked ? "need you" : working ? "working" : s.agents.empty() ? "no agents" : "agents");
      std::string rest;
      if (blocked && working) rest = std::to_string(working) + " working";
      if (done) rest += (rest.empty() ? "" : ", ") + std::to_string(done) + " done";
      lv_label_set_text(counts[0], rest.c_str());
      return;
    }

    for (lv_obj_t* o : counts) show(o, online);
    show(list, online);
    if (!online) {
      show(needs, false);
      show(usage, false);
      return;
    }
    lv_label_set_text_fmt(counts[0], "%d waiting", blocked);
    lv_label_set_text_fmt(counts[1], "%d working", working);
    lv_label_set_text_fmt(counts[2], "%d done", done);
    show(counts[0], blocked > 0);
    show(counts[2], done > 0);
    if (s.agents.empty()) {
      lv_label_set_text(counts[1], "No agents running");
      lv_obj_set_style_text_color(counts[1], color::dim(), 0);
    } else {
      lv_obj_set_style_text_color(counts[1], color::accent(), 0);
    }

    const std::string req = requestLine(s);
    lv_label_set_text(needs, req.empty() ? "" : ("Needs you: " + req).c_str());
    show(needs, !req.empty());

    for (size_t i = 0; i < rows.size(); i++) {
      const bool has = i < s.agents.size();
      show(lv_obj_get_parent(rows[i][0]), has);
      if (!has) continue;
      const pm::Agent& a = s.agents[i];
      lv_obj_set_style_bg_color(rows[i][0], stateColor(a.state), 0);
      lv_label_set_text(rows[i][1], agentName(a, bigCard).c_str());
      lv_label_set_text(rows[i][2], age(a).c_str());
    }
    const std::string u = usageLine(s);
    lv_label_set_text(usage, u.c_str());
    show(usage, !u.empty());
  };
}

}  // namespace

PHILO_WIDGET("moshi", "moshi-hook", "Coding agents on your machines, through moshi-hook: approve, deny or answer them",
             kAllSizes, R"([{"key":"host","label":"Host","type":"text","default":"","maxLen":16,"ui":"moshiHost"}])",
             moshiWidget);
