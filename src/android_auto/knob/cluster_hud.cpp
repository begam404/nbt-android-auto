// cluster_hud - text encoding, FBlock instance and vehicle profile for nbt_cluster (REQ-091 A4).
// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
#include "cluster_hud.hpp"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

namespace cluster_hud {

size_t terminatorLength(TextEncoding enc)
{
    return enc == kUtf16 ? 2 : 1;
}

size_t charCount(const std::string& s)
{
    size_t n = 0;
    for (size_t i = 0; i < s.size();) {
        const unsigned char c = (unsigned char)s[i];
        size_t step = 1;
        if ((c & 0xE0) == 0xC0)
            step = 2;
        else if ((c & 0xF0) == 0xE0)
            step = 3;
        else if ((c & 0xF8) == 0xF0)
            step = 4;
        if (i + step > s.size())
            step = 1; // broken lead byte: count one and go on
        i += step;
        ++n;
    }
    return n;
}

std::string cutChars(const std::string& s, size_t maxChars)
{
    size_t i = 0;
    for (size_t n = 0; n < maxChars && i < s.size(); ++n) {
        const unsigned char c = (unsigned char)s[i];
        size_t step = 1;
        if ((c & 0xE0) == 0xC0)
            step = 2;
        else if ((c & 0xF0) == 0xE0)
            step = 3;
        else if ((c & 0xF8) == 0xF0)
            step = 4;
        if (i + step > s.size())
            step = 1;
        i += step;
    }
    return s.substr(0, i);
}

std::string toIso(const std::string& s)
{
    std::string o;
    for (size_t i = 0; i < s.size();) {
        unsigned char c = (unsigned char)s[i];
        if (c < 0x80) { o += (char)c; ++i; continue; }
        unsigned cp = 0; size_t n = 0;
        if ((c & 0xE0) == 0xC0) { cp = c & 0x1F; n = 2; } else if ((c & 0xF0) == 0xE0) { cp = c & 0x0F; n = 3; }
        else if ((c & 0xF8) == 0xF0) { cp = c & 0x07; n = 4; } else { ++i; continue; }
        if (i + n > s.size()) break;
        for (size_t k = 1; k < n; ++k) cp = (cp << 6) | ((unsigned char)s[i + k] & 0x3F);
        i += n;
        if (cp >= 0xA0 && cp <= 0xFF) o += (char)cp; else if (cp == 0x20AC) o += (char)0xA4; else o += '?';
    }
    return o;
}

std::string toUtf16Be(const std::string& s)
{
    std::string o;
    for (size_t i = 0; i < s.size();) {
        unsigned char c = (unsigned char)s[i];
        unsigned cp = 0; size_t n = 0;
        if (c < 0x80) { cp = c; n = 1; }
        else if ((c & 0xE0) == 0xC0) { cp = c & 0x1F; n = 2; }
        else if ((c & 0xF0) == 0xE0) { cp = c & 0x0F; n = 3; }
        else if ((c & 0xF8) == 0xF0) { cp = c & 0x07; n = 4; }
        else { cp = '?'; n = 1; }
        if (i + n > s.size()) { cp = '?'; n = 1; }
        else {
            for (size_t k = 1; k < n; ++k) cp = (cp << 6) | ((unsigned char)s[i + k] & 0x3F);
            // overlong / out-of-range sequences are not accepted: one '?' instead of a wrong character
            const unsigned minCp = n == 1 ? 0u : n == 2 ? 0x80u : n == 3 ? 0x800u : 0x10000u;
            if (cp < minCp || cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF))
                cp = '?';
        }
        i += n;
        if (cp > 0xFFFF)
            cp = '?'; // no surrogate pairs: the cluster's field cannot show them anyway
        o += (char)((cp >> 8) & 0xFF);
        o += (char)(cp & 0xFF);
    }
    return o;
}

std::string encode(TextEncoding enc, const std::string& utf8)
{
    switch (enc) {
        case kUtf16: return toUtf16Be(utf8);
        case kUtf8: return utf8;
        case kIso885915:
        default: return toIso(utf8);
    }
}

Profile defaultProfile()
{
    Profile p;
    p.name = "6wb";
    p.blockInst = 0x00;
    p.enc = kIso885915;
    p.streetInst = 0x1A;
    p.distInst = 0x1B;
    p.unitInst = 0x1C;
    p.distUnitCombined = false;
    p.icons = true;
    p.lanes = true;
    p.areaInst = 0x17;
    p.bar = true;
    p.streetChars = 15;
    return p;
}

Profile sixWaHudProfile()
{
    Profile p;
    p.name = "6wa-hud";
    p.blockInst = 0x02;          // HUDTerminal instance 02 = windshield HUD (to be confirmed on the car)
    p.enc = kUtf16;              // Korean needs a 16 bit encoding; 0x00 = UTF-16 in the MOST string header
    p.streetInst = 0x1A;
    p.distInst = 0x1B;
    p.unitInst = 0x00;           // distance and unit share one field on the HUD
    p.distUnitCombined = true;
    p.icons = false;             // no RoadIcon areas known in the HUD: bitmaps stay off
    p.lanes = false;
    p.areaInst = 0x00;           // no container known: nothing to show/hide
    p.bar = false;
    p.streetChars = 15;
    return p;
}

std::vector<unsigned char> textParams(unsigned inst, TextEncoding enc, const std::string& utf8)
{
    std::vector<unsigned char> b;
    b.push_back((unsigned char)((inst >> 8) & 0xFF));
    b.push_back((unsigned char)(inst & 0xFF));
    b.push_back((unsigned char)enc);
    const std::string body = encode(enc, utf8);
    b.insert(b.end(), body.begin(), body.end());
    for (size_t i = 0; i < terminatorLength(enc); ++i)
        b.push_back(0);
    return b;
}

std::vector<unsigned char> fieldTextParams(const Profile& p, int field, const std::string& utf8)
{
    unsigned inst = 0;
    if (field == 0) inst = p.streetInst;
    else if (field == 1) inst = p.distInst;
    else if (field == 2) inst = p.unitInst;
    if (!inst)
        return std::vector<unsigned char>();
    return textParams(inst, p.enc, utf8);
}

namespace {

std::string trim(const std::string& s)
{
    size_t a = 0, b = s.size();
    while (a < b && (s[a] == ' ' || s[a] == '\t' || s[a] == '\r')) ++a;
    while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t' || s[b - 1] == '\r')) --b;
    return s.substr(a, b - a);
}

// a trailing comment starts at a '#' that follows white space ("fblock = 02   # HUD"); a '#' inside a value stays
std::string stripComment(const std::string& s)
{
    for (size_t i = 0; i < s.size(); ++i)
        if (s[i] == '#' && (i == 0 || s[i - 1] == ' ' || s[i - 1] == '\t'))
            return trim(s.substr(0, i));
    return s;
}

std::string lower(const std::string& s)
{
    std::string o = s;
    for (size_t i = 0; i < o.size(); ++i)
        if (o[i] >= 'A' && o[i] <= 'Z')
            o[i] = (char)(o[i] - 'A' + 'a');
    return o;
}

std::string lineText(int lineNo)
{
    char buf[24];
    snprintf(buf, sizeof(buf), "line %d", lineNo);
    return std::string(buf);
}

bool parseBool(const std::string& v, bool* out)
{
    const std::string s = lower(trim(v));
    if (s == "1" || s == "on" || s == "yes" || s == "true") { *out = true; return true; }
    if (s == "0" || s == "off" || s == "no" || s == "false") { *out = false; return true; }
    return false;
}

bool parseInstance(const std::string& v, unsigned* out)
{
    const std::string s = trim(v);
    if (s.empty())
        return false;
    const int base = (s.size() > 2 && s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) ? 16 : 10;
    char* end = 0;
    const unsigned long n = strtoul(base == 16 ? s.c_str() + 2 : s.c_str(), &end, base);
    if (!end || *end != 0 || n > 0xFFFF)
        return false;
    *out = (unsigned)n;
    return true;
}

} // namespace

bool parseEncoding(const std::string& name, TextEncoding* out)
{
    const std::string s = lower(trim(name));
    if (s == "utf16" || s == "utf-16" || s == "utf16be" || s == "00" || s == "0x00") { *out = kUtf16; return true; }
    if (s == "iso" || s == "iso8859" || s == "iso-8859-15" || s == "latin1" || s == "01" || s == "0x01") {
        *out = kIso885915; return true;
    }
    if (s == "utf8" || s == "utf-8" || s == "02" || s == "0x02") { *out = kUtf8; return true; }
    return false;
}

const char* encodingName(TextEncoding enc)
{
    switch (enc) {
        case kUtf16: return "utf16";
        case kUtf8: return "utf8";
        case kIso885915:
        default: return "iso";
    }
}

bool parseBlockInst(const std::string& value, unsigned char* out)
{
    unsigned n = 0;
    if (!parseInstance(value, &n) || n > 0xFF)
        return false;
    *out = (unsigned char)n;
    return true;
}

bool parseProfileName(const std::string& name, Profile* out)
{
    const std::string s = lower(trim(name));
    if (s == "6wb" || s == "cluster" || s == "default") { *out = defaultProfile(); return true; }
    if (s == "6wa-hud" || s == "6wa" || s == "hud" || s == "f10") { *out = sixWaHudProfile(); return true; }
    return false;
}

bool applyProfileName(const std::string& name, Profile& p, std::string* error)
{
    Profile np;
    if (!parseProfileName(name, &np)) {
        if (error)
            *error = "unknown profile '" + trim(name) + "' (6wb | 6wa-hud)";
        return false;
    }
    p = np;
    return true;
}

int parseSettings(const std::string& text, Profile& p, std::string* error)
{
    int applied = 0;
    size_t i = 0;
    int lineNo = 0;
    while (i <= text.size()) {
        size_t e = text.find('\n', i);
        if (e == std::string::npos)
            e = text.size();
        const std::string raw = text.substr(i, e - i);
        i = e + 1;
        ++lineNo;
        std::string line = trim(raw);
        if (line.empty() || line[0] == '#')
            continue;
        const size_t eq = line.find('=');
        if (eq == std::string::npos) {
            if (error && error->empty())
                *error = lineText(lineNo) + ": no '=' (ignored)";
            continue;
        }
        const std::string key = lower(stripComment(trim(line.substr(0, eq))));
        const std::string value = stripComment(trim(line.substr(eq + 1)));
        bool ok = true;
        if (key == "profile") {
            ok = applyProfileName(value, p, error);
        } else if (key == "fblock" || key == "inst" || key == "fblock_inst") {
            unsigned char v = 0;
            ok = parseBlockInst(value, &v);
            if (ok) p.blockInst = v;
        } else if (key == "encoding" || key == "text_encoding" || key == "enc") {
            TextEncoding v = kIso885915;
            ok = parseEncoding(value, &v);
            if (ok) p.enc = v;
        } else if (key == "street" || key == "street_inst") {
            unsigned v = 0;
            ok = parseInstance(value, &v);
            if (ok) p.streetInst = v;
        } else if (key == "dist" || key == "dist_inst") {
            unsigned v = 0;
            ok = parseInstance(value, &v);
            if (ok) p.distInst = v;
        } else if (key == "unit" || key == "unit_inst") {
            unsigned v = 0;
            ok = parseInstance(value, &v);
            if (ok) p.unitInst = v;
        } else if (key == "dist_unit" || key == "dist_unit_combined") {
            ok = parseBool(value, &p.distUnitCombined);
        } else if (key == "icons") {
            ok = parseBool(value, &p.icons);
        } else if (key == "lanes") {
            ok = parseBool(value, &p.lanes);
        } else if (key == "area" || key == "area_inst") {
            unsigned v = 0;
            ok = parseInstance(value, &v);
            if (ok) p.areaInst = v;
        } else if (key == "bar") {
            ok = parseBool(value, &p.bar);
        } else if (key == "street_chars") {
            unsigned v = 0;
            ok = parseInstance(value, &v);
            if (ok) p.streetChars = v;
        } else {
            continue; // unknown key: ignored on purpose
        }
        if (ok)
            ++applied;
        else if (error && error->empty())
            *error = lineText(lineNo) + ": key '" + key + "': value '" + value +
                     "' not understood (kept the previous value)";
    }
    return applied;
}

} // namespace cluster_hud
