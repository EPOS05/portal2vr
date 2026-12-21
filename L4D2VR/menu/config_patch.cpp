#include "config_patch.h"
#include <cctype>
#include <cmath>
#include <cstdio>

namespace menu {

std::string formatConfigNumber(double v)
{
    char buf[64];
    std::snprintf(buf, sizeof(buf), "%.4f", v);
    std::string s = buf;
    while (s.size() > 1 && s.back() == '0' && s[s.size() - 2] != '.') s.pop_back();
    if (s == "-0.0") s = "0.0";
    return s;
}

namespace {

// Splits "  Key = value   # comment" into its parts; false when the line isn't a "key=value" line.
bool splitLine(const std::string& line, std::string& key, size_t& valueBegin, size_t& valueEnd)
{
    size_t i = 0;
    while (i < line.size() && (line[i] == ' ' || line[i] == '\t')) ++i;
    size_t k0 = i;
    while (i < line.size() && (std::isalnum((unsigned char)line[i]) || line[i] == '_')) ++i;
    if (i == k0) return false;
    key = line.substr(k0, i - k0);
    size_t j = i;
    while (j < line.size() && (line[j] == ' ' || line[j] == '\t')) ++j;
    if (j >= line.size() || line[j] != '=') return false;
    ++j;
    while (j < line.size() && (line[j] == ' ' || line[j] == '\t')) ++j;
    valueBegin = j;
    size_t end = line.find('#', j);
    if (end == std::string::npos) end = line.size();
    while (end > valueBegin && (line[end - 1] == ' ' || line[end - 1] == '\t')) --end;
    valueEnd = end;
    return true;
}

} // namespace

std::string patchConfig(const std::string& text, const std::vector<std::pair<std::string, std::string>>& changes)
{
    const std::string nl = text.find("\r\n") != std::string::npos ? "\r\n" : "\n";
    std::vector<std::string> lines;
    size_t pos = 0;
    while (pos < text.size())
    {
        size_t e = text.find('\n', pos);
        std::string l = text.substr(pos, e == std::string::npos ? std::string::npos : e - pos);
        if (!l.empty() && l.back() == '\r') l.pop_back();
        lines.push_back(l);
        if (e == std::string::npos) break;
        pos = e + 1;
    }

    for (const auto& ch : changes)
    {
        bool done = false;
        for (std::string& l : lines)
        {
            std::string key;
            size_t b, e;
            if (splitLine(l, key, b, e) && key == ch.first)
            {
                l = l.substr(0, b) + ch.second + l.substr(e);
                done = true;
                break;
            }
        }
        if (!done) lines.push_back(ch.first + "=" + ch.second);
    }

    std::string out;
    for (const std::string& l : lines) out += l + nl;
    return out;
}

} // namespace menu
