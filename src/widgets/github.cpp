// SPDX-License-Identifier: GPL-3.0-or-later
// A GitHub user's open PRs, repos, followers and public activity. Without a
// token GitHub allows 60 requests an hour per address, so it checks every
// 15 minutes.
#include <memory>
#include <string>
#include <vector>

#include "feed_data.h"
#include "feeds.h"
#include "widgets/widget.h"

namespace {

using namespace widgets;
using namespace ui;

constexpr uint32_t kEverySec = 15 * 60;

struct Watch {
  feeds::Handle feed;
  uint32_t ver = 0;
};

struct State {
  Watch user, prs, events;
  lv_obj_t *prsNum, *reposNum, *followersNum = nullptr, *note;
  std::vector<lv_obj_t*> lines;
  bool haveUser = false;
};

void setCount(lv_obj_t* l, int n) {
  if (!l) return;
  char b[16];
  snprintf(b, sizeof b, "%d", n);
  lv_label_set_text(l, b);
}

void problem(State& s, const std::string& err) {
  if (!s.haveUser) lv_label_set_text(s.note, err.c_str());
}

void tick(State& s) {
  feeds::Snapshot snap;
  std::string err;
  if (feeds::latest(s.user.feed, s.user.ver, snap)) {
    philo::GithubUser u;
    if (feeds::read(snap, err, [&](const std::string& j, std::string& e) { return philo::parseGithubUser(j, u, e); })) {
      s.haveUser = true;
      setCount(s.reposNum, u.repos);
      setCount(s.followersNum, u.followers);
      lv_label_set_text(s.note, "");
    } else {
      problem(s, err);
    }
  }
  if (feeds::latest(s.prs.feed, s.prs.ver, snap)) {
    int n = 0;
    if (feeds::read(snap, err, [&](const std::string& j, std::string& e) { return philo::parseSearchCount(j, n, e); }))
      setCount(s.prsNum, n);
    else
      problem(s, err);
  }
  if (s.events.feed && feeds::latest(s.events.feed, s.events.ver, snap)) {
    std::vector<std::string> got;
    if (feeds::read(snap, err, [&](const std::string& j, std::string& e) {
          return philo::parseGithubEvents(j, got, s.lines.size(), e);
        })) {
      if (got.empty()) got.push_back("No recent public activity");
      for (size_t i = 0; i < s.lines.size(); ++i)
        lv_label_set_text(s.lines[i], i < got.size() ? got[i].c_str() : "");
    } else {
      problem(s, err);
    }
  }
}

Tick githubWidget(lv_obj_t* card, const Ctx& c) {
  const std::string user = c.str("user");
  auto s = std::make_shared<State>();
  column(card, 12);
  header(card, c, ("GitHub  " + user).c_str());
  lv_obj_t* stats = row(card);
  lv_obj_set_flex_align(stats, LV_FLEX_ALIGN_SPACE_AROUND, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  static const char* const caps[] = {"Open PRs", "Repos", "Followers"};
  lv_obj_t** nums[] = {&s->prsNum, &s->reposNum, &s->followersNum};
  for (int i = 0; i < (c.small() ? 2 : 3); ++i) {
    lv_obj_t* b = box(stats);
    lv_obj_set_size(b, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(b, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(b, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    *nums[i] = label(b, c.small() ? &philo_num_48 : &philo_num_96, i == 0 ? color::good() : color::text(), "--");
    label(b, &lv_font_montserrat_20, color::dim(), caps[i]);
  }
  s->note = label(card, &lv_font_montserrat_16, color::dim(), "Loading...");
  const int lines = std::max(0, (c.h - (c.small() ? 170 : 230)) / 44);
  for (int i = 0; i < lines && i < 8; ++i) {
    lv_obj_t* l = label(card, &lv_font_montserrat_20, color::text(), "");
    lv_label_set_long_mode(l, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_width(l, LV_PCT(100));
    s->lines.push_back(l);
  }

  s->user.feed = feeds::subscribe({philo::githubUserUrl(user), kEverySec});
  s->prs.feed = feeds::subscribe({philo::githubOpenPrsUrl(user), kEverySec});
  if (!s->lines.empty()) s->events.feed = feeds::subscribe({philo::githubEventsUrl(user), kEverySec});
  return [s]() { tick(*s); };
}

}  // namespace

PHILO_WIDGET("github", "GitHub", "A user's open PRs, repos, followers and public activity", kAllSizes,
             R"([{"key":"user","label":"User","type":"text","default":"octocat"}])", githubWidget);
