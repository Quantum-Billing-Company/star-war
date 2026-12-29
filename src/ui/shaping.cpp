// Arabic contextual shaping and right-to-left ordering for the UI text.
#include "ui.h"

namespace ns {

// ---------------- Arabic shaping ----------------
namespace {
struct ArabicForms { uint16_t iso, fin, ini, med; };
// Index: codepoint - 0x621, for 0x621..0x64A.
const ArabicForms kForms[] = {
    {0xFE80, 0, 0, 0},                // 621 hamza
    {0xFE81, 0xFE82, 0, 0},           // 622
    {0xFE83, 0xFE84, 0, 0},           // 623
    {0xFE85, 0xFE86, 0, 0},           // 624
    {0xFE87, 0xFE88, 0, 0},           // 625
    {0xFE89, 0xFE8A, 0xFE8B, 0xFE8C}, // 626
    {0xFE8D, 0xFE8E, 0, 0},           // 627 alef
    {0xFE8F, 0xFE90, 0xFE91, 0xFE92}, // 628
    {0xFE93, 0xFE94, 0, 0},           // 629
    {0xFE95, 0xFE96, 0xFE97, 0xFE98}, // 62A
    {0xFE99, 0xFE9A, 0xFE9B, 0xFE9C}, // 62B
    {0xFE9D, 0xFE9E, 0xFE9F, 0xFEA0}, // 62C
    {0xFEA1, 0xFEA2, 0xFEA3, 0xFEA4}, // 62D
    {0xFEA5, 0xFEA6, 0xFEA7, 0xFEA8}, // 62E
    {0xFEA9, 0xFEAA, 0, 0},           // 62F
    {0xFEAB, 0xFEAC, 0, 0},           // 630
    {0xFEAD, 0xFEAE, 0, 0},           // 631
    {0xFEAF, 0xFEB0, 0, 0},           // 632
    {0xFEB1, 0xFEB2, 0xFEB3, 0xFEB4}, // 633
    {0xFEB5, 0xFEB6, 0xFEB7, 0xFEB8}, // 634
    {0xFEB9, 0xFEBA, 0xFEBB, 0xFEBC}, // 635
    {0xFEBD, 0xFEBE, 0xFEBF, 0xFEC0}, // 636
    {0xFEC1, 0xFEC2, 0xFEC3, 0xFEC4}, // 637
    {0xFEC5, 0xFEC6, 0xFEC7, 0xFEC8}, // 638
    {0xFEC9, 0xFECA, 0xFECB, 0xFECC}, // 639
    {0xFECD, 0xFECE, 0xFECF, 0xFED0}, // 63A
    {0, 0, 0, 0}, {0, 0, 0, 0}, {0, 0, 0, 0}, {0, 0, 0, 0}, {0, 0, 0, 0},  // 63B-63F
    {0x0640, 0x0640, 0x0640, 0x0640}, // 640 tatweel
    {0xFED1, 0xFED2, 0xFED3, 0xFED4}, // 641
    {0xFED5, 0xFED6, 0xFED7, 0xFED8}, // 642
    {0xFED9, 0xFEDA, 0xFEDB, 0xFEDC}, // 643
    {0xFEDD, 0xFEDE, 0xFEDF, 0xFEE0}, // 644 lam
    {0xFEE1, 0xFEE2, 0xFEE3, 0xFEE4}, // 645
    {0xFEE5, 0xFEE6, 0xFEE7, 0xFEE8}, // 646
    {0xFEE9, 0xFEEA, 0xFEEB, 0xFEEC}, // 647
    {0xFEED, 0xFEEE, 0, 0},           // 648
    {0xFEEF, 0xFEF0, 0, 0},           // 649
    {0xFEF1, 0xFEF2, 0xFEF3, 0xFEF4}, // 64A
};

bool isArabicLetter(uint32_t c) { return c >= 0x621 && c <= 0x64A && kForms[c - 0x621].iso != 0; }
bool isHaraka(uint32_t c) { return (c >= 0x64B && c <= 0x652) || c == 0x670; }
bool joinsBefore(uint32_t c) { return isArabicLetter(c) && kForms[c - 0x621].ini != 0; }  // can connect to next letter
bool isArabicChar(uint32_t c) { return (c >= 0x600 && c <= 0x6FF) || (c >= 0xFE70 && c <= 0xFEFF); }
bool isLtrStrong(uint32_t c) { return (c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= 0xC0 && c < 0x250); }

std::vector<uint32_t> decodeUtf8(const std::string& s) {
    std::vector<uint32_t> out;
    for (size_t i = 0; i < s.size();) {
        unsigned char c = s[i];
        uint32_t cp;
        int n;
        if (c < 0x80) { cp = c; n = 1; }
        else if ((c >> 5) == 6) { cp = c & 0x1F; n = 2; }
        else if ((c >> 4) == 14) { cp = c & 0x0F; n = 3; }
        else { cp = c & 0x07; n = 4; }
        for (int k = 1; k < n && i + k < s.size(); ++k) cp = (cp << 6) | (s[i + k] & 0x3F);
        out.push_back(cp);
        i += n;
    }
    return out;
}
}  // namespace

std::vector<uint32_t> shapeText(const std::string& utf8) {
    std::vector<uint32_t> in = decodeUtf8(utf8);
    bool rtl = false;
    std::vector<uint32_t> cps;
    for (uint32_t c : in) {
        if (isHaraka(c)) continue;  // drop diacritics
        if (isArabicChar(c)) rtl = true;
        cps.push_back(c);
    }
    if (!rtl) return cps;
    // Contextual forms and lam-alef ligatures (logical order).
    std::vector<uint32_t> shaped;
    for (size_t i = 0; i < cps.size(); ++i) {
        uint32_t c = cps[i];
        if (!isArabicLetter(c)) { shaped.push_back(c); continue; }
        bool prevJoins = i > 0 && joinsBefore(cps[i - 1]);
        // Lam + alef
        if (c == 0x644 && i + 1 < cps.size()) {
            uint32_t n = cps[i + 1];
            uint16_t lig = 0;
            if (n == 0x622) lig = 0xFEF5;
            else if (n == 0x623) lig = 0xFEF7;
            else if (n == 0x625) lig = 0xFEF9;
            else if (n == 0x627) lig = 0xFEFB;
            if (lig) {
                shaped.push_back(prevJoins ? lig + 1u : lig);
                ++i;
                continue;
            }
        }
        bool nextJoins = i + 1 < cps.size() && isArabicLetter(cps[i + 1]);
        const ArabicForms& f = kForms[c - 0x621];
        bool canJoinNext = f.ini != 0;
        uint32_t g;
        if (prevJoins && nextJoins && canJoinNext) g = f.med;
        else if (prevJoins) g = f.fin ? f.fin : f.iso;
        else if (nextJoins && canJoinNext) g = f.ini;
        else g = f.iso;
        shaped.push_back(g);
    }
    // Visual order: right-to-left paragraph with left-to-right runs for
    // Latin letters and numbers (with their separators).
    std::vector<std::vector<uint32_t>> runs;
    std::vector<bool> runLtr;
    for (size_t i = 0; i < shaped.size();) {
        uint32_t c = shaped[i];
        bool ltr = isLtrStrong(c);
        size_t j = i + 1;
        if (ltr) {
            while (j < shaped.size()) {
                uint32_t d = shaped[j];
                if (isLtrStrong(d)) { ++j; continue; }
                // Keep separators inside a number or phrase if an LTR char follows.
                if ((d == '.' || d == ':' || d == '/' || d == ',' || d == '%' || d == ' ' || d == '-' || d == '+') &&
                    j + 1 < shaped.size() && isLtrStrong(shaped[j + 1])) { ++j; continue; }
                if (d == '%') { ++j; continue; }
                break;
            }
        } else {
            while (j < shaped.size() && !isLtrStrong(shaped[j])) ++j;
        }
        runs.emplace_back(shaped.begin() + i, shaped.begin() + j);
        runLtr.push_back(ltr);
        i = j;
    }
    std::vector<uint32_t> out;
    for (int r = int(runs.size()) - 1; r >= 0; --r) {
        if (runLtr[r]) {
            out.insert(out.end(), runs[r].begin(), runs[r].end());
        } else {
            for (int k = int(runs[r].size()) - 1; k >= 0; --k) {
                uint32_t c = runs[r][k];
                // Mirror brackets.
                if (c == '(') c = ')'; else if (c == ')') c = '(';
                out.push_back(c);
            }
        }
    }
    return out;
}

}  // namespace ns
