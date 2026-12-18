// p5r_guide.h with a made-up walkthrough (the package ships none; the player supplies theirs): day
// headers with and without ordinals, the preface and undated headers dropped, "Monthly Progress"
// after its day, the in-game day falling back to the last listed day, slot highlighting (with
// "Daytime" for the afternoon), warnings, answers, typographic punctuation and pixel wrapping.
#include <cstdio>
#include <cstdlib>
#include <string>
#include "p5r_guide.h"

static void check(bool ok, const char* what) {
    if (!ok) {
        std::fprintf(stderr, "FAIL: %s\n", what);
        std::exit(1);
    }
}

static const char* Text = "Walkthrough preface\n"
                          "~Objectives~\n"
                          "Not a day.\n"
                          "---------------\n"
                          "~April 9th~\n"
                          "---------------\n"
                          "Morning\n"
                          "\n"
                          "-Lesson-\n"
                          "\n"
                          "Question: Which answer?\n"
                          "Option B: \xe2\x80\x9cThis one.\xe2\x80\x9d\n"
                          "Knowledge UP +2\n"
                          "\n"
                          "Evening\n"
                          "\n"
                          "IMPORTANT! IMPORTANT! IMPORTANT!\n"
                          "\n"
                          "Save before you sleep \xe2\x80\x94 really.\n"
                          "\n"
                          "Go to bed.\n"
                          "~April 30~\n"
                          "Daytime\n"
                          "Free day.\n"
                          "Evening\n"
                          "Rest.\n"
                          "~Monthly Progress~\n"
                          "Summary.\n"
                          "~May 2nd~\n"
                          "After School\n"
                          "A very long line of words that needs to be wrapped onto more than one row.\n";

int main() {
    using namespace p5r_guide;
    const std::string text = Text;
    const auto e = Index(text);
    check(e.size() == 4, "four entries: two days, a summary, a day");
    check(e[0].title == "April 9th" && e[0].key == DateKey(4, 9), "April 9th keyed");
    check(e[1].title == "April 30" && e[1].key == DateKey(4, 30), "header without ordinal");
    check(e[2].progress && e[2].key == e[1].key, "Monthly Progress follows its day");
    check(e[3].key == DateKey(5, 2), "May 2nd");
    check(DateKey(3, 1) > DateKey(12, 31), "March is late in the in-game year");

    bool exact = false;
    check(Today(e, DateKey(4, 9), &exact) == 0 && exact, "a listed day");
    check(Today(e, DateKey(4, 12), &exact) == 0 && !exact, "an unlisted day: the last before it");
    check(Today(e, DateKey(5, 1), &exact) == 1 && !exact, "never the summary");
    check(Today(e, DateKey(4, 8), &exact) == -1, "before the first day");

    Metrics m; // no font yet: the conservative estimate
    auto body = [&](int i) {
        return std::string_view(text).substr(e[static_cast<size_t>(i)].begin,
                                             e[static_cast<size_t>(i)].end - e[static_cast<size_t>(i)].begin);
    };
    Layout l = Build(body(0), m, 5, 1130, 5); // Evening
    check(l.rows.front().kind == Slot && l.rows.front().text == "Morning", "first row is a slot");
    check(l.rows[1].kind == Section && l.rows[1].text == "Lesson", "no gap under a heading");
    bool answer = false, quote = false, warn_head = false, warn_body = false, rule = false;
    for (const auto& r : l.rows) {
        answer |= r.kind == Answer && r.text == "Option B: \"This one.\"";
        quote |= r.text.find('\xe2') != std::string::npos;
        warn_head |= r.kind == Warning && r.text == "IMPORTANT!";
        warn_body |= r.kind == Warning && r.text == "Save before you sleep - really.";
        rule |= r.text.find("---") != std::string::npos;
    }
    check(answer && !quote, "answer kept, quotes made ASCII");
    check(warn_head && warn_body, "warning header and its paragraph");
    check(!rule, "rule lines dropped");
    check(l.now_row >= 0 && l.rows[static_cast<size_t>(l.now_row)].text == "Evening" &&
              l.rows[static_cast<size_t>(l.now_row)].kind == SlotNow,
          "Evening highlighted");
    check(Build(body(0), m, 5, 1130, 2).rows.front().kind == SlotNow, "lunchtime: still Morning");
    check(Build(body(0), m, 5, 1130, -1).now_row == -1, "no highlight off today");
    check(Build(body(1), m, 5, 1130, 3).now_row == 0, "Daytime is the afternoon");
    // an entry that starts later than the game's phase: a note says what comes next
    const Layout early = Build(body(3), m, 5, 1130, 1); // May 2nd's After School, seen in the morning
    std::string note;
    for (const auto& r : early.rows) {
        if (r.kind != Warning)
            break;
        note += (note.empty() ? "" : " ") + r.text;
    }
    check(early.now_row == -1 &&
              note == "Nothing in the guide for the morning: free time, or the story plays it. "
                      "Next: After School.",
          "the next slot is named");
    check(Build(body(3), m, 5, 1130, -1).rows.front().kind == Slot, "no note off today");

    // wrapping: with a font every row fits the width, and the words survive in order
    Metrics font;
    font.line_height = 48;
    for (auto& a : font.advance)
        a = 24;
    const Layout w = Build(body(3), font, 5, 400, -1);
    std::string joined;
    for (const auto& r : w.rows) {
        check(font.Width(r.text, 5) <= 400.0f, "row fits");
        if (r.kind == Body)
            joined += (joined.empty() ? "" : " ") + r.text;
    }
    check(w.rows.size() > 3, "the long line wrapped");
    check(joined == "A very long line of words that needs to be wrapped onto more than one row.",
          "words kept in order");
    std::puts("p5r guide: ok");
    return 0;
}
