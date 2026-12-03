#include "core/Gesture.h"

#include <algorithm>
#include <charconv>
#include <cstdlib>

namespace ft
{
namespace
{

[[nodiscard]] std::string_view Trim(std::string_view text) noexcept
{
    const auto space = [](char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; };
    while (!text.empty() && space(text.front()))
        text.remove_prefix(1);
    while (!text.empty() && space(text.back()))
        text.remove_suffix(1);
    return text;
}

[[nodiscard]] bool ReadBool(std::string_view text, bool &out) noexcept
{
    if (text == "1" || text == "true" || text == "TRUE" || text == "True" || text == "yes" || text == "on")
        return out = true, true;
    if (text == "0" || text == "false" || text == "FALSE" || text == "False" || text == "no" || text == "off")
        return out = false, true;
    return false;
}

[[nodiscard]] bool ReadNumber(std::string_view text, double &out)
{
    const std::string copy(text);
    char *end = nullptr;
    const double value = std::strtod(copy.c_str(), &end);
    if (copy.empty() || end != copy.c_str() + copy.size())
        return false;
    out = value;
    return true;
}

// "1.5 -2 0" or "1.5, -2, 0".
[[nodiscard]] bool ReadTriple(std::string_view text, std::array<float, 3> &out)
{
    std::array<float, 3> read{};
    std::size_t n = 0;
    std::string token;
    const auto flush = [&]() {
        if (token.empty())
            return true;
        double v = 0.0;
        if (n >= 3 || !ReadNumber(token, v))
            return false;
        read[n++] = static_cast<float>(v);
        token.clear();
        return true;
    };
    for (const char c : text)
    {
        if (c == ' ' || c == '\t' || c == ',')
        {
            if (!flush())
                return false;
        }
        else
            token.push_back(c);
    }
    if (!flush() || n != 3)
        return false;
    out = read;
    return true;
}

} // namespace

double GestureIni::HandAt() const noexcept
{
    return fps > 0.0 ? handFrame / fps : 0.0;
}

double GestureIni::Length() const noexcept
{
    return fps > 0.0 ? frames / fps : 0.0;
}

GestureIni ParseGestureIni(std::string_view text, std::vector<std::string> &notes)
{
    GestureIni ini;
    std::string section;
    while (!text.empty())
    {
        const auto newline = text.find('\n');
        const std::string_view raw = text.substr(0, newline);
        text.remove_prefix(newline == std::string_view::npos ? text.size() : newline + 1);

        const std::string_view line = Trim(raw);
        if (line.empty() || line.front() == ';' || line.front() == '#')
            continue;
        if (line.front() == '[')
        {
            const auto close = line.find(']');
            section = close == std::string_view::npos ? std::string{} : std::string(line.substr(1, close - 1));
            continue;
        }
        if (section != "Gesture")
            continue;
        const auto equals = line.find('=');
        if (equals == std::string_view::npos)
            continue;
        const std::string key(Trim(line.substr(0, equals)));
        std::string_view value = Trim(line.substr(equals + 1));
        if (const auto comment = value.find_first_of(";#"); comment != std::string_view::npos)
            value = Trim(value.substr(0, comment));

        const auto bad = [&](const char *what) {
            notes.push_back("[Gesture] " + key + " \"" + std::string(value) + "\" is not " + what +
                            " -- keeping the default");
        };
        double number = 0.0;
        if (key == "enabled")
        {
            if (!ReadBool(value, ini.enabled))
                bad("true or false");
        }
        else if (key == "hideLeftHand")
        {
            if (!ReadBool(value, ini.hideLeftHand))
                bad("true or false");
        }
        else if (key == "showSettings")
        {
            if (!ReadBool(value, ini.showSettings))
                bad("true or false");
        }
        else if (key == "handFrame" || key == "frames" || key == "fps" || key == "scale")
        {
            if (!ReadNumber(value, number) || number <= 0.0)
            {
                bad("a positive number");
                continue;
            }
            if (key == "handFrame")
                ini.handFrame = static_cast<int>(number);
            else if (key == "frames")
                ini.frames = static_cast<int>(number);
            else if (key == "fps")
                ini.fps = number;
            else
                ini.scale = static_cast<float>(number);
        }
        else if (key == "bottle")
        {
            if (value.empty())
                bad("a model's path");
            else
                ini.bottle = std::string(value);
        }
        else if (key == "offset" || key == "rotation")
        {
            if (!ReadTriple(value, key == "offset" ? ini.offset : ini.rotation))
                bad("three numbers");
        }
    }
    ini.frames = (std::max)(ini.frames, 2);
    if (ini.handFrame >= ini.frames)
    {
        notes.push_back("[Gesture] handFrame " + std::to_string(ini.handFrame) + " is not within the clip's " +
                        std::to_string(ini.frames) + " frames -- using its middle");
        ini.handFrame = ini.frames / 2;
    }
    return ini;
}

std::string WithGestureSection(std::string_view text, const GestureIni &ini)
{
    const auto number = [](double v) {
        std::string out = std::to_string(v);
        while (out.size() > 1 && out.back() == '0')
            out.pop_back();
        if (!out.empty() && out.back() == '.')
            out.pop_back();
        return out == "-0" ? std::string("0") : out;
    };
    const auto triple = [&](const std::array<float, 3> &t) {
        return number(t[0]) + " " + number(t[1]) + " " + number(t[2]);
    };
    std::string block = "[Gesture]\n";
    block += "; Written by the Settings page. See the shipped FollowerTactics.ini for what each line means.\n";
    block += std::string("enabled = ") + (ini.enabled ? "true" : "false") + "\n";
    block += "handFrame = " + std::to_string(ini.handFrame) + "\n";
    block += "frames = " + std::to_string(ini.frames) + "\n";
    block += "fps = " + number(ini.fps) + "\n";
    block += "bottle = " + ini.bottle + "\n";
    block += "offset = " + triple(ini.offset) + "\n";
    block += "rotation = " + triple(ini.rotation) + "\n";
    block += "scale = " + number(ini.scale) + "\n";
    block += std::string("hideLeftHand = ") + (ini.hideLeftHand ? "true" : "false") + "\n";
    block += std::string("showSettings = ") + (ini.showSettings ? "true" : "false") + "\n";

    // Every line but the old section's, from its header to the next one.
    std::string out;
    bool inGesture = false;
    bool replaced = false;
    while (!text.empty())
    {
        const auto newline = text.find('\n');
        const std::string_view raw = text.substr(0, newline == std::string_view::npos ? text.size() : newline + 1);
        text.remove_prefix(raw.size());
        const std::string_view line = Trim(raw);
        if (!line.empty() && line.front() == '[')
        {
            const auto close = line.find(']');
            const bool gesture = close != std::string_view::npos && line.substr(1, close - 1) == "Gesture";
            if (gesture && !replaced)
            {
                out += block;
                replaced = true;
            }
            inGesture = gesture;
            if (gesture)
                continue;
            if (!out.empty() && out.back() != '\n')
                out += '\n';
        }
        if (inGesture)
            continue;
        out += raw;
    }
    if (!replaced)
    {
        if (!out.empty() && out.back() != '\n')
            out += '\n';
        if (!out.empty())
            out += '\n';
        out += block;
    }
    return out;
}

bool GestureShouldBegin(float distance, float reach, float pace, double handAt) noexcept
{
    if (distance <= reach)
        return true;
    const double speed = (std::max)(pace, kGestureSlowestPace);
    return (distance - reach) / speed <= handAt;
}

bool GestureOverdue(double age, double handAt) noexcept
{
    return age > handAt + kGestureGraceSeconds;
}

} // namespace ft
