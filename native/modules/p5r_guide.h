// SPDX-FileCopyrightText: Copyright 2026 Eden DSMod fork
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
// GUIDE page: a day-by-day walkthrough the PLAYER supplies, shown for the in-game date.
//
// The package ships no walkthrough text. The player puts a plain-text walkthrough in the
// companion's "user:" folder (<Eden data>/dualscreen/user/01005CA01580E000/p5r_walkthrough.txt,
// PACKAGE_FORMAT.md §3.11); the module reads it with read_romfs("user:...") and this header turns
// it into rows the page draws. Nothing here knows any walkthrough's content, only its shape:
//
//   ~April 12th~             a day header (ordinal optional: "~April 30~"); "~Date Unknown~" is
//                            the opening, "~Monthly Progress~" a summary after the day before it.
//                            Any other "~...~" line ends the entry before it and is skipped.
//   ---------------          rule lines: dropped
//   Morning / After School   time slots (exact line): drawn as bars, the current one highlighted
//   -Lesson-                 section titles
//   NOTE! / IMPORTANT! ...   warnings: the header and the paragraph after it
//   Option C: "..."          answers and gains ("Option", "... UP +N", "Obtain ...")
//
// Entries before the first day header (the guide's preface) are not shown. Rows are wrapped to a
// pixel width with the game font's own advances, measured the way the runtime's label measures
// them (Canvas::MeasureText: glyph height = text_scale * 5 px, advance * that / line_height), so a
// row never needs the label's own wrapping and every row has one fixed height.
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <string>
#include <string_view>
#include <vector>

namespace p5r_guide {

inline constexpr std::string_view FileName = "p5r_walkthrough.txt";
inline constexpr size_t MaxFileBytes = 8u << 20;
inline constexpr size_t MaxRows = 400; // the manifest's repeat count

enum Kind : int {
    Body = 0,
    Slot = 1,      // a time slot that is not now
    Section = 2,   // -Title-
    Warning = 3,   // NOTE! / IMPORTANT! and the paragraph after it
    Answer = 4,    // Option X, stat gains, items obtained
    Blank = 5,     // paragraph gap
    SlotNow = 6,   // the time slot the game is in (only on today's entry)
};

struct Row {
    std::string text;
    int kind{Body};
};

struct Entry {
    std::string title; // "April 12th", "Date Unknown", "Monthly Progress"
    int key{-1};       // MonthOrder * 100 + day (April 0 .. March 11); -1 before April 9th
    bool progress{};   // "~Monthly Progress~": reachable with NEXT, never "today"
    size_t begin{}, end{}; // byte range of the body (after the header line)
};

// Calendar order of the in-game year: April 0 .. March 11 (-1 = not a month).
inline int MonthOrder(int month) {
    return month >= 1 && month <= 12 ? (month + 8) % 12 : -1;
}
inline int DateKey(int month, int day) {
    const int order = MonthOrder(month);
    return order < 0 || day < 1 || day > 31 ? -1 : order * 100 + day;
}

inline int MonthNumber(std::string_view name) {
    static constexpr std::array<std::string_view, 12> Names{
        "January", "February", "March",     "April",   "May",      "June",
        "July",    "August",   "September", "October", "November", "December"};
    for (size_t i = 0; i < Names.size(); ++i)
        if (name == Names[i])
            return static_cast<int>(i) + 1;
    return 0;
}

inline std::string_view Trim(std::string_view s) {
    while (!s.empty() && (s.front() == ' ' || s.front() == '\t' || s.front() == '\r'))
        s.remove_prefix(1);
    while (!s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == '\r'))
        s.remove_suffix(1);
    return s;
}

// "~April 12th~" / "~April 30~" -> month 4, day 12; 0 when the line is not a dated header.
inline bool ParseDayHeader(std::string_view inner, int& month, int& day) {
    const size_t space = inner.find(' ');
    if (space == std::string_view::npos)
        return false;
    month = MonthNumber(inner.substr(0, space));
    std::string_view rest = inner.substr(space + 1);
    day = 0;
    size_t i = 0;
    while (i < rest.size() && rest[i] >= '0' && rest[i] <= '9' && i < 2)
        day = day * 10 + (rest[i++] - '0');
    const std::string_view suffix = rest.substr(i);
    const bool ordinal = suffix.empty() || suffix == "st" || suffix == "nd" || suffix == "rd" ||
                         suffix == "th";
    return month != 0 && i > 0 && ordinal && day >= 1 && day <= 31;
}

// Index the walkthrough: every "~...~" header line starts an entry. Entries before the first
// dated header other than "Date Unknown" are dropped (the preface), and so is any undated header.
inline std::vector<Entry> Index(std::string_view text) {
    std::vector<Entry> out;
    size_t pos = 0;
    bool open = false; // the last header was kept, so its body runs to this header
    int last_key = -1;
    while (pos < text.size()) {
        size_t eol = text.find('\n', pos);
        if (eol == std::string_view::npos)
            eol = text.size();
        const std::string_view line = Trim(text.substr(pos, eol - pos));
        if (line.size() >= 3 && line.front() == '~' && line.back() == '~') {
            if (open)
                out.back().end = pos;
            open = false;
            const std::string_view inner = line.substr(1, line.size() - 2);
            int month = 0, day = 0;
            Entry e;
            e.title = std::string(inner);
            e.begin = eol < text.size() ? eol + 1 : eol;
            if (ParseDayHeader(inner, month, day)) {
                e.key = DateKey(month, day);
                open = e.key >= 0;
            } else if (inner == "Date Unknown" && out.empty()) {
                e.key = -1;
                open = true;
            } else if (inner == "Monthly Progress" && !out.empty()) {
                e.key = last_key;
                e.progress = true;
                open = true;
            }
            if (open) {
                last_key = e.key;
                out.push_back(std::move(e));
            }
        }
        pos = eol + 1;
    }
    if (open)
        out.back().end = text.size();
    return out;
}

// The entry for an in-game date: the last dated entry on or before it. `exact` says whether the
// guide lists that very day. -1 when the date is before every entry (or unknown).
inline int Today(const std::vector<Entry>& entries, int key, bool* exact = nullptr) {
    int best = -1;
    for (size_t i = 0; i < entries.size(); ++i) {
        if (entries[i].progress || entries[i].key > key)
            continue;
        if (best < 0 || entries[i].key > entries[static_cast<size_t>(best)].key)
            best = static_cast<int>(i);
    }
    if (exact)
        *exact = best >= 0 && entries[static_cast<size_t>(best)].key == key;
    return best;
}

// UTF-8 to the ASCII the game font has: typographic quotes, dashes and ellipses become their
// ASCII forms, Latin letters with accents lose them, tabs become spaces, anything else is dropped.
inline std::string Ascii(std::string_view s) {
    std::string out;
    out.reserve(s.size());
    for (size_t i = 0; i < s.size();) {
        const unsigned char c = static_cast<unsigned char>(s[i]);
        if (c < 0x80) {
            out += c == '\t' ? ' ' : static_cast<char>(c);
            ++i;
            continue;
        }
        unsigned cp = 0;
        size_t n = 0;
        if ((c & 0xE0) == 0xC0) {
            cp = c & 0x1F;
            n = 2;
        } else if ((c & 0xF0) == 0xE0) {
            cp = c & 0x0F;
            n = 3;
        } else if ((c & 0xF8) == 0xF0) {
            cp = c & 0x07;
            n = 4;
        } else {
            ++i;
            continue;
        }
        if (i + n > s.size())
            break;
        for (size_t k = 1; k < n; ++k)
            cp = (cp << 6) | (static_cast<unsigned char>(s[i + k]) & 0x3F);
        i += n;
        switch (cp) {
        case 0x2018: case 0x2019: case 0x2032: out += '\''; break;
        case 0x201C: case 0x201D: case 0x2033: out += '"'; break;
        case 0x2010: case 0x2011: case 0x2012: case 0x2013: case 0x2014: case 0x2212: out += '-'; break;
        case 0x2026: out += "..."; break;
        case 0x00A0: out += ' '; break;
        case 0x00D7: out += 'x'; break;
        case 0x2192: out += "->"; break;
        case 0x2605: case 0x2606: out += '*'; break;
        default:
            if (cp >= 0xC0 && cp <= 0xFF) {
                static constexpr char Fold[] = "AAAAAAACEEEEIIIIDNOOOOOxOUUUUYPsaaaaaaaceeeeiiiidnooooo/ouuuuypy";
                out += Fold[cp - 0xC0];
            }
            break;
        }
    }
    return out;
}

// The runtime label's text width (Canvas::MeasureText) for the game font. Until the module has
// decoded the font, a conservative average (wider than any real line) keeps rows from overflowing.
struct Metrics {
    std::array<uint16_t, 0xA0> advance{}; // code points 0x20..0xBF
    uint32_t line_height{};
    bool ok() const {
        return line_height > 0;
    }
    float Width(std::string_view s, int scale) const {
        const float wanted = static_cast<float>(scale) * 5.0f;
        if (!ok())
            return static_cast<float>(s.size()) * wanted * 0.62f;
        const float ratio = wanted / static_cast<float>(line_height);
        float pen = 0;
        for (const char ch : s) {
            const unsigned cp = static_cast<unsigned char>(ch);
            const uint16_t a = cp >= 0x20 && cp < 0x20 + advance.size() ? advance[cp - 0x20] : 0;
            pen += a ? static_cast<float>(a) * ratio : wanted * 0.5f;
        }
        return pen;
    }
};

// Greedy word wrap to `width` px; a word wider than a row is cut by characters.
inline void Wrap(std::string_view text, int kind, const Metrics& m, int scale, float width,
                 std::vector<Row>& out) {
    std::string line;
    auto flush = [&] {
        out.push_back({line, kind});
        line.clear();
    };
    size_t i = 0;
    while (i < text.size()) {
        while (i < text.size() && text[i] == ' ')
            ++i;
        size_t j = text.find(' ', i);
        if (j == std::string_view::npos)
            j = text.size();
        std::string_view word = text.substr(i, j - i);
        i = j;
        if (word.empty())
            continue;
        std::string candidate = line.empty() ? std::string(word) : line + ' ' + std::string(word);
        if (m.Width(candidate, scale) <= width) {
            line = std::move(candidate);
            continue;
        }
        if (!line.empty())
            flush();
        while (m.Width(word, scale) > width) { // one very long word: cut it
            size_t n = 1;
            while (n < word.size() && m.Width(word.substr(0, n + 1), scale) <= width)
                ++n;
            out.push_back({std::string(word.substr(0, n)), kind});
            word.remove_prefix(n);
        }
        line = std::string(word);
    }
    if (!line.empty())
        flush();
}

// Time slots in day order, the same numbering as the game's phase (p5r_reader.h Phases: 0 Early
// Morning .. 6 Late Night); "Daytime" (weekends and holidays) sits with the afternoon.
inline int SlotOrder(std::string_view line) {
    struct S {
        std::string_view name;
        int order;
    };
    static constexpr std::array<S, 8> Slots{{{"Early Morning", 0},
                                             {"Morning", 1},
                                             {"Lunchtime", 2},
                                             {"Daytime", 3},
                                             {"Afternoon", 3},
                                             {"After School", 4},
                                             {"Evening", 5},
                                             {"Late Night", 6}}};
    for (const auto& s : Slots)
        if (line == s.name)
            return s.order;
    return -1;
}

inline bool StartsWith(std::string_view s, std::string_view p) {
    return s.size() >= p.size() && s.substr(0, p.size()) == p;
}
inline bool IsAnswer(std::string_view s) {
    if (StartsWith(s, "Option ") || StartsWith(s, "Answer") || StartsWith(s, "Obtain "))
        return true;
    for (const std::string_view stat : {"Knowledge UP", "Guts UP", "Proficiency UP",
                                        "Kindness UP", "Charm UP"})
        if (StartsWith(s, stat))
            return true;
    return false;
}

struct Layout {
    std::vector<Row> rows;
    int now_row{-1}; // the highlighted slot's row (follow target), -1 none
};

// One entry's rows. `phase_order` (the game's phase, 0..6) >= 0 highlights the latest slot at or before it (today only).
inline Layout Build(std::string_view body, const Metrics& m, int scale, float width,
                    int phase_order) {
    Layout out;
    // first pass: logical lines with kinds
    std::vector<Row> logical;
    bool warn_header = false, warn_para = false;
    size_t pos = 0;
    while (pos <= body.size()) {
        size_t eol = body.find('\n', pos);
        if (eol == std::string_view::npos)
            eol = body.size();
        const std::string ascii = Ascii(body.substr(pos, eol - pos));
        const std::string_view line = Trim(ascii);
        pos = eol + 1;
        if (line.empty()) {
            if (warn_para)
                warn_para = false;
            // a paragraph gap, but none right under a heading
            if (!logical.empty() && !warn_header && logical.back().kind != Blank &&
                logical.back().kind != Slot && logical.back().kind != Section)
                logical.push_back({"", Blank});
            continue;
        }
        if (line.find_first_not_of('-') == std::string_view::npos)
            continue; // rule line
        if (warn_header) { // the paragraph after a warning header
            warn_header = false;
            warn_para = true;
        }
        if (SlotOrder(line) >= 0) {
            logical.push_back({std::string(line), Slot});
            continue;
        }
        if (line.size() > 2 && line.front() == '-' && line.back() == '-') {
            logical.push_back({std::string(Trim(line.substr(1, line.size() - 2))), Section});
            continue;
        }
        if (StartsWith(line, "HIGHLY IMPORTANT!") || StartsWith(line, "IMPORTANT!") ||
            line == "NOTE!" || line == "WARNING!") {
            const std::string_view head = StartsWith(line, "HIGHLY") ? "HIGHLY IMPORTANT!"
                                          : StartsWith(line, "IMPORTANT")
                                              ? "IMPORTANT!"
                                              : line;
            logical.push_back({std::string(head), Warning});
            warn_header = true;
            continue;
        }
        logical.push_back({std::string(line), warn_para ? Warning : IsAnswer(line) ? Answer : Body});
    }
    while (!logical.empty() && logical.back().kind == Blank)
        logical.pop_back();
    // the slot to highlight: the latest one at or before the game's phase
    int now_logical = -1, best = -1;
    if (phase_order >= 0)
        for (size_t i = 0; i < logical.size(); ++i)
            if (logical[i].kind == Slot) {
                const int o = SlotOrder(logical[i].text);
                if (o <= phase_order && o >= best) {
                    best = o;
                    now_logical = static_cast<int>(i);
                }
            }
    // nothing listed for the game's phase yet: say so, and which slot comes next, so a day whose
    // entry starts later (an Evening-only day seen in the afternoon) doesn't look cut off
    if (phase_order >= 0 && now_logical < 0) {
        static constexpr std::array<std::string_view, 7> Names{
            "early morning", "morning", "lunchtime", "afternoon", "after school", "evening",
            "late night"};
        std::string next;
        for (const auto& r : logical)
            if (r.kind == Slot && SlotOrder(r.text) > phase_order) {
                next = r.text;
                break;
            }
        if (!next.empty() && phase_order < static_cast<int>(Names.size())) {
            Wrap("Nothing in the guide for the " + std::string(Names[phase_order]) +
                     ": free time, or the story plays it. Next: " + next + ".",
                 Warning, m, scale, width, out.rows);
            out.rows.push_back({"", Blank});
        }
    }
    for (size_t i = 0; i < logical.size() && out.rows.size() < MaxRows; ++i) {
        const Row& r = logical[i];
        if (r.kind == Blank) {
            out.rows.push_back(r);
            continue;
        }
        const int kind = static_cast<int>(i) == now_logical ? SlotNow : r.kind;
        if (kind == SlotNow)
            out.now_row = static_cast<int>(out.rows.size());
        Wrap(r.text, kind, m, scale, width, out.rows);
    }
    if (out.rows.size() > MaxRows) {
        out.rows.resize(MaxRows - 1);
        out.rows.push_back({"(this day continues in the file: it is longer than the page)", Warning});
    }
    return out;
}

// "April 12th" -> "APRIL 12TH" for the page title.
inline std::string Upper(std::string_view s) {
    std::string out(s);
    for (char& c : out)
        if (c >= 'a' && c <= 'z')
            c = static_cast<char>(c - 'a' + 'A');
    return out;
}

} // namespace p5r_guide
