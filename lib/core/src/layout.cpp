// SPDX-License-Identifier: GPL-3.0-or-later
#include "layout.h"

#include <algorithm>

namespace philo {

namespace {

// used[half][row][col]
struct Grid {
  bool used[2][2][2] = {};

  bool empty() const {
    for (auto& h : used)
      for (auto& r : h)
        for (bool c : r)
          if (c) return false;
    return true;
  }

  // At a given spot only; at is lined up for the size (atFits).
  bool placeAt(Placed& p, int at) {
    const int h = at / 4, r = at / 2 % 2, c = at % 2;
    switch (p.size) {
      case Size::Full:
        if (!empty()) return false;
        mark(0, 0, 0, 2, 2);
        mark(1, 0, 0, 2, 2);
        p.half = p.col = p.row = 0;
        return true;
      case Size::Half: return free(h, 0, 0, 2, 2) && set(p, h, 0, 0, 2, 2);
      case Size::Quarter: return free(h, r, 0, 2, 1) && set(p, h, r, 0, 2, 1);
      default: return free(h, r, c, 1, 1) && set(p, h, r, c, 1, 1);
    }
  }

  bool place(Placed& p) {
    switch (p.size) {
      case Size::Full:
        if (!empty()) return false;
        mark(0, 0, 0, 2, 2);
        mark(1, 0, 0, 2, 2);
        p.half = p.col = p.row = 0;
        return true;
      case Size::Half:
        for (int h = 0; h < 2; ++h) {
          if (free(h, 0, 0, 2, 2)) return set(p, h, 0, 0, 2, 2);
        }
        return false;
      case Size::Quarter:
        for (int h = 0; h < 2; ++h)
          for (int r = 0; r < 2; ++r)
            if (free(h, r, 0, 2, 1)) return set(p, h, r, 0, 2, 1);
        return false;
      default:
        for (int h = 0; h < 2; ++h)
          for (int r = 0; r < 2; ++r)
            for (int c = 0; c < 2; ++c)
              if (!used[h][r][c]) return set(p, h, r, c, 1, 1);
        return false;
    }
  }

 private:
  bool free(int h, int r0, int c0, int w, int hh) const {
    for (int r = r0; r < r0 + hh; ++r)
      for (int c = c0; c < c0 + w; ++c)
        if (used[h][r][c]) return false;
    return true;
  }
  void mark(int h, int r0, int c0, int w, int hh) {
    for (int r = r0; r < r0 + hh; ++r)
      for (int c = c0; c < c0 + w; ++c) used[h][r][c] = true;
  }
  bool set(Placed& p, int h, int r, int c, int w, int hh) {
    mark(h, r, c, w, hh);
    p.half = h;
    p.row = r;
    p.col = c;
    return true;
  }
};

}  // namespace

std::vector<LayoutPage> pack(const std::vector<PageCfg>& pages) {
  std::vector<LayoutPage> out;
  for (size_t pi = 0; pi < pages.size(); ++pi) {
    const auto& ws = pages[pi].widgets;
    if (ws.empty()) continue;
    LayoutPage cur;
    cur.srcPage = int(pi);
    Grid g;
    std::vector<bool> done(ws.size());
    for (size_t wi = 0; wi < ws.size(); ++wi) {
      if (!atFits(ws[wi].size, ws[wi].at)) continue;
      Placed p;
      p.src = int(wi);
      p.size = ws[wi].size;
      if (g.placeAt(p, ws[wi].at)) {
        cur.items.push_back(p);
        done[wi] = true;
      }
    }
    for (size_t wi = 0; wi < ws.size(); ++wi) {
      if (done[wi]) continue;
      Placed p;
      p.src = int(wi);
      p.size = ws[wi].size;
      if (g.place(p)) cur.items.push_back(p);
    }
    std::sort(cur.items.begin(), cur.items.end(), [](const Placed& a, const Placed& b) { return a.src < b.src; });
    out.push_back(std::move(cur));
  }
  if (out.empty()) out.push_back(LayoutPage{});
  return out;
}

Rect gridCells(const Placed& p, bool portrait) {
  int w = 1, h = 1;
  switch (p.size) {
    case Size::Full:
      return portrait ? Rect{0, 0, 2, 4} : Rect{0, 0, 4, 2};
    case Size::Half: w = h = 2; break;
    case Size::Quarter: w = 2; break;
    default: break;
  }
  if (portrait) return {p.col, p.half * 2 + p.row, w, h};
  return {p.half * 2 + p.col, p.row, w, h};
}

Rect pixelRect(const Placed& p, int screenW, int screenH) {
  const bool portrait = screenH > screenW;
  const int cols = portrait ? 2 : 4, rows = portrait ? 4 : 2;
  const Rect g = gridCells(p, portrait);
  // Edges from integer division of the whole, so cells tile without gaps.
  const int x0 = g.x * screenW / cols, x1 = (g.x + g.w) * screenW / cols;
  const int y0 = g.y * screenH / rows, y1 = (g.y + g.h) * screenH / rows;
  return {x0, y0, x1 - x0, y1 - y0};
}

}  // namespace philo
