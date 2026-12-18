// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later

// GUIDE page (p5r_guide.h): the player's own walkthrough, read from the companion's "user:" folder,
// shown for the in-game day. SampleGuide reads the file (once, retried while it is missing and the
// page is open), picks the entry and lays it out; PublishGuide publishes guide.* while the page is
// open, and only the rows near the scroll position (the page has hundreds of rows).
//
// guide.* outputs (all but guide.available only while the page is open):
//   guide.available 1 (always): this module has the page, so the package shows the GUIDE buttons
//   guide.missing   1: no walkthrough file in the user folder (the page explains where it goes)
//   guide.count     rows of the shown entry          guide.key  entry shown + 1 (the scroll reset)
//   guide.follow    a row the body scrolls to (for a few samples after opening / NOW), else -1
//   guide.has_prev, guide.has_next, guide.is_today
//   guide.title     "APRIL 12TH"     guide.sub  how the entry relates to the in-game day
//   guide.line.N.text / guide.line.N.kind   row N (p5r_guide::Kind)
// Actions: guide_day -1 / 1 (previous / next entry), 0 (back to the in-game day);
//          guide_now (back to the in-game day and scroll to the current time slot).

#include "p5r_reader.h"

namespace p5r_module {

namespace {
// Must match the manifest's GUIDE page (tools/p5r/guide_page.py).
constexpr int GuideScale = 5;           // row label text_scale
constexpr float GuideWidth = 1130.0f;   // usable row width, px
constexpr s64 GuideRowH = 38;           // scroll region row_h
constexpr s64 GuideViewH = 772;         // scroll region height
constexpr unsigned GuideRetry = 300;    // samples between reads of a missing file (~5 s)
constexpr unsigned GuideFollowTicks = 4; // samples the follow row is published
} // namespace

void Reader::GuideFont(uint32_t line_height, const uint16_t* advance, size_t count) {
    std::lock_guard lock(guide_font_mutex);
    guide_metrics = {};
    for (size_t i = 0; i < count && i < guide_metrics.advance.size(); ++i)
        guide_metrics.advance[i] = advance[i];
    guide_metrics.line_height = line_height;
    ++guide_font_gen;
}

bool Reader::GuideLoad() {
    if (!host.read_romfs)
        return false;
    const std::string path = "user:" + std::string(p5r_guide::FileName);
    std::string data;
    std::vector<char> chunk(256 * 1024);
    while (data.size() < p5r_guide::MaxFileBytes) {
        const size_t n =
            host.read_romfs(host.userdata, path.c_str(), data.size(), chunk.data(), chunk.size());
        data.append(chunk.data(), std::min(n, chunk.size()));
        if (n < chunk.size())
            break;
    }
    auto entries = p5r_guide::Index(data);
    if (entries.empty())
        return false;
    guide_text = std::move(data);
    guide_entries = std::move(entries);
    if (host.log) {
        char message[128];
        std::snprintf(message, sizeof(message), "P5R guide: %zu entries from user:%s (%zu bytes)",
                      guide_entries.size(), p5r_guide::FileName.data(), guide_text.size());
        host.log(host.userdata, EDEN_DSMOD_LOG_INFO, message);
    }
    return true;
}

void Reader::GuideOpen() {
    guide_view = -1;
    guide_follow = GuideFollowTicks;
    guide_retry = 0; // a file added since the last try is read now
}

bool Reader::GuideAction(std::string_view name, s64 argument) {
    if (name == "guide_now") {
        GuideOpen();
        return true;
    }
    if (name != "guide_day" || guide_entries.empty())
        return false;
    if (argument == 0) {
        GuideOpen();
        return true;
    }
    if (argument != -1 && argument != 1)
        return false;
    const int from = guide_entry >= 0 ? guide_entry : 0;
    const int to = std::clamp(from + static_cast<int>(argument), 0,
                              static_cast<int>(guide_entries.size()) - 1);
    guide_view = to;
    guide_follow = 0;
    return true;
}

void Reader::SampleGuide(const Snapshot& next) {
    if (next.ready && next.date_ready) {
        guide_key = p5r_guide::DateKey(next.date_month, next.date_day);
        guide_phase = next.date_phase;
    }
    if (ui_page != PageGuide)
        return;
    if (!guide_loaded) {
        if (guide_retry > 0) {
            --guide_retry;
            return;
        }
        guide_loaded = GuideLoad();
        if (!guide_loaded) {
            guide_retry = GuideRetry;
            return;
        }
    }
    guide_today = p5r_guide::Today(guide_entries, guide_key, &guide_exact);
    guide_entry = guide_view >= 0 ? guide_view : std::max(guide_today, 0);
    // today's entry highlights the current slot; only when the guide lists the day itself
    const int phase = guide_entry == guide_today && guide_exact ? guide_phase : -1;
    p5r_guide::Metrics metrics;
    unsigned font_gen;
    {
        std::lock_guard lock(guide_font_mutex);
        metrics = guide_metrics;
        font_gen = guide_font_gen;
    }
    if (guide_entry != guide_built_entry || phase != guide_built_phase ||
        font_gen != guide_built_font) {
        const auto& e = guide_entries[static_cast<size_t>(guide_entry)];
        guide_layout = p5r_guide::Build(
            std::string_view(guide_text).substr(e.begin, e.end - e.begin), metrics, GuideScale,
            GuideWidth, phase);
        guide_built_entry = guide_entry;
        guide_built_phase = phase;
        guide_built_font = font_gen;
    }
    if (guide_follow > 0)
        --guide_follow;
}

void Reader::PublishGuide() const {
    I64("guide.available", 1); // a module with the page: the package shows its GUIDE buttons
    if (ui_page != PageGuide)
        return;
    I64("guide.missing", guide_loaded ? 0 : 1);
    if (!guide_loaded || guide_entry < 0)
        return;
    const auto& e = guide_entries[static_cast<size_t>(guide_entry)];
    const auto& rows = guide_layout.rows;
    I64("guide.count", static_cast<s64>(rows.size()));
    I64("guide.key", guide_entry + 1);
    I64("guide.follow", guide_follow > 0 && guide_view < 0 ? guide_layout.now_row : -1);
    I64("guide.has_prev", guide_entry > 0);
    I64("guide.has_next", guide_entry + 1 < static_cast<int>(guide_entries.size()));
    const bool today = guide_entry == guide_today;
    I64("guide.is_today", today);
    Text("guide.title", p5r_guide::Upper(e.title).c_str());
    std::string sub;
    if (e.progress)
        sub = "MONTH SUMMARY";
    else if (today && guide_exact)
        sub = "TODAY";
    else if (today)
        sub = "NO ENTRY FOR TODAY: THE LAST DAY BEFORE IT";
    else if (guide_today >= 0)
        sub = guide_entry > guide_today ? "AHEAD OF TODAY" : "BEFORE TODAY";
    Text("guide.sub", sub.c_str());
    // the rows near the scroll position (one tick behind); all of them when it is unknown
    s64 first = 0, last = static_cast<s64>(rows.size());
    if (host.get_i64) {
        const s64 offset = host.get_i64(host.userdata, "@scroll:guide.body", -1);
        if (offset >= 0) {
            first = std::max<s64>(0, offset / GuideRowH - 6);
            last = std::min<s64>(last, offset / GuideRowH + GuideViewH / GuideRowH + 8);
        }
    }
    char name[48];
    for (s64 i = first; i < last; ++i) {
        const auto& r = rows[static_cast<size_t>(i)];
        std::snprintf(name, sizeof(name), "guide.line.%lld.text", static_cast<long long>(i));
        Text(name, r.text.c_str());
        std::snprintf(name, sizeof(name), "guide.line.%lld.kind", static_cast<long long>(i));
        I64(name, r.kind);
    }
}

} // namespace p5r_module
