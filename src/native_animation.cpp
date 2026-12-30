#include "pch.h"
#include "native_animation.h"
#include "svg_source.h"
#include "svg_guard.h"
#include "lunasvg.h"
#include "plutovg.h"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <map>
#if defined(_MSC_VER) && _MSC_VER < 1920
#include <sstream>
#endif
#include <string_view>

namespace {
using View = std::string_view;
using Numbers = std::vector<double>;
using Tag = lunasvg::AnimationSource::Tag;
constexpr View spaces = " \t\r\n";

View trim(View s)
{
    auto first = s.find_first_not_of(spaces);
    return first == View::npos ? View{} : s.substr(first, s.find_last_not_of(spaces) - first + 1);
}

View take(View& s, char delimiter)
{
    auto n = s.find(delimiter);
    auto part = trim(s.substr(0, n));
    s = n == View::npos ? View{} : trim(s.substr(n + 1));
    return part;
}

bool read_number(View& s, double& value)
{
    if (s.empty()) return false;
    auto end = s.data() + s.size();
    auto result = std::from_chars(s.data(), end, value);
    if (result.ec != std::errc{} || !std::isfinite(value) || std::abs(value) > 1e7)
        return false;
    s.remove_prefix(result.ptr - s.data());
    return true;
}

bool numbers(View s, Numbers& values)
{
    while (!s.empty())
    {
        double v;
        if (values.size() >= 4 || !read_number(s, v)) return false;
        values.push_back(v);
        s = trim(s);
        if (!s.empty() && s.front() == ',') s = trim(s.substr(1));
    }
    return !values.empty();
}

bool seconds(View s, double& value)
{
    if (!read_number(s, value)) return false;
    if (s == "ms") value /= 1000;
    else if (!s.empty() && s != "s") return false;
    return true;
}

std::string number(double v)
{
#if defined(_MSC_VER) && _MSC_VER < 1920
    // VS 2017 lacks floating-point to_chars with explicit precision.
    std::ostringstream stream;
    stream.imbue(std::locale::classic());
    stream.precision(4);
    stream << std::fixed << v;
    return stream.str();
#else
    char buffer[48];
    auto end = std::to_chars(buffer, buffer + sizeof(buffer), v, std::chars_format::fixed, 4);
    return std::string(buffer, end.ptr);
#endif
}

struct Key
{
    double time = 0;
    Numbers values;
    Numbers curve;
    bool explicitTiming = false;

    double ease(double fraction) const
    {
        if (curve.empty() || fraction <= 0 || fraction >= 1) return fraction;
        // Solve x(t) first. CSS allows y to overshoot the interval.
        auto cubic = [](double t, double a, double b) {
            double u = 1 - t;
            return 3 * u * t * (u * a + t * b) + t * t * t;
        };
        double lo = 0, hi = 1;
        for (int i = 0; i < 18; ++i)
        {
            double t = (lo + hi) / 2;
            if (cubic(t, curve[0], curve[2]) < fraction) lo = t;
            else hi = t;
        }
        return cubic((lo + hi) / 2, curve[1], curve[3]);
    }

    bool spline(View s)
    {
        return numbers(s, curve) && curve.size() == 4 && curve[0] >= 0 && curve[0] <= 1
            && curve[2] >= 0 && curve[2] <= 1;
    }
};

struct Track
{
    lunasvg::Element target;
    std::string attribute, transform, base, commands;
    double begin = 0, duration = 0;
    bool motion = false, auto_rotate = false;
    std::vector<Key> keys;

    void apply(double now)
    {
        if (now < begin) return;
        double phase = std::fmod(now - begin, duration) / duration;
        auto next = std::upper_bound(keys.begin() + 1, keys.end(), phase,
            [](double t, const Key& k) { return t < k.time; });
        if (next == keys.end()) --next;
        const auto& prev = *(next - 1);
        double t = prev.ease((phase - prev.time) / (next->time - prev.time));
        auto mix = [&](size_t i) {
            return number(prev.values[i] + t * (next->values[i] - prev.values[i]));
        };
        std::string result;
        if (motion)
        {
            result = "translate(" + mix(0) + " " + mix(1) + ") ";
            if (auto_rotate)
            {
                double angle = std::atan2(next->values[1] - prev.values[1],
                    next->values[0] - prev.values[0]);
                result += "rotate(" + number(angle * 57.29577951308232) + ") ";
            }
            result += base;
        }
        else if (attribute == "d")
        {
            size_t i = 0;
            for (char c : commands)
            {
                result += c;
                int count = c == 'Z' ? 0 : c == 'C' ? 6 : 2;
                while (count--) result += mix(i++) + " ";
            }
        }
        else
        {
            if (!transform.empty()) result = transform + "(";
            for (size_t i = 0; i < prev.values.size(); ++i)
                result += (i ? " " : "") + mix(i);
            if (!transform.empty()) result += ")";
        }
        target.setAttribute(attribute, result);
    }
};

using Path = std::unique_ptr<plutovg_path_t, decltype(&plutovg_path_destroy)>;
Path parse_path(View s)
{
    Path path(plutovg_path_create(), plutovg_path_destroy);
    if (!path || s.empty() || s.size() > 65536 ||
        !plutovg_path_parse(path.get(), s.data(), static_cast<int>(s.size())))
        path.reset();
    return path;
}

// Use PlutoVG's absolute segments so relative and implicit commands interpolate consistently.
bool morph(Track& track, View s, Key& key)
{
    auto path = parse_path(s);
    if (!path) return false;
    struct Data { std::string commands; Numbers values; } data;
    plutovg_path_traverse(path.get(), [](void* ctx, plutovg_path_command_t op,
        const plutovg_point_t* p, int count) {
        auto& d = *static_cast<Data*>(ctx);
        d.commands += "MLCZ"[op];
        if (op != PLUTOVG_PATH_COMMAND_CLOSE)
            for (int i = 0; i < count; ++i)
            {
                d.values.push_back(p[i].x);
                d.values.push_back(p[i].y);
            }
    }, &data);
    if (track.keys.empty()) track.commands = data.commands;
    if (data.commands != track.commands || data.values.empty() || data.values.size() > 16384)
        return false;
    for (double v : data.values)
        if (!std::isfinite(v) || std::abs(v) > 1e7) return false;
    key.values = std::move(data.values);
    return true;
}

bool trajectory(Track& track, View s)
{
    auto path = parse_path(s);
    if (!path) return false;
    // Check control points before flattening. The traversal callback cannot
    // interrupt subdivision of overlarge or non-finite curves.
    plutovg_path_iterator_t it;
    plutovg_path_iterator_init(&it, path.get());
    double budget = 1e6;
    plutovg_point_t previous{};
    while (plutovg_path_iterator_has_next(&it))
    {
        plutovg_point_t points[3];
        auto op = plutovg_path_iterator_next(&it, points);
        int count = op == PLUTOVG_PATH_COMMAND_CUBIC_TO ? 3 : 1;
        for (int i = 0; i < count; ++i)
        {
            auto p = points[i];
            budget -= std::hypot(double(p.x) - previous.x, double(p.y) - previous.y);
            if (!std::isfinite(budget) || budget < 0) return false;
            previous = p;
        }
    }

    // Accumulated length gives paced motion even on non-uniform Bezier curves.
    struct Route { std::vector<Key> keys; bool valid = true; } route;
    plutovg_path_traverse_flatten(path.get(), [](void* ctx, plutovg_path_command_t op,
        const plutovg_point_t* p, int n) {
        auto& r = *static_cast<Route*>(ctx);
        if (!r.valid || n != 1 || r.keys.size() >= 16384 ||
            (op == PLUTOVG_PATH_COMMAND_MOVE_TO && !r.keys.empty()))
        {
            r.valid = false;
            return;
        }
        double length = 0;
        if (!r.keys.empty())
        {
            const auto& last = r.keys.back();
            double step = std::hypot(p->x - last.values[0], p->y - last.values[1]);
            length = last.time + step;
            if (length <= last.time) return;
        }
        r.keys.push_back({length, {p->x, p->y}});
    }, &route);
    if (!route.valid || route.keys.size() < 2) return false;
    double length = route.keys.back().time;
    if (!std::isfinite(length) || length <= 0) return false;
    double prior = -1;
    for (auto& k : route.keys)
    {
        k.time /= length;
        if (k.time <= prior) return false;
        prior = k.time;
    }
    track.keys = std::move(route.keys);
    track.motion = true;
    track.attribute = "transform";
    track.base = track.target.getAttribute("transform");
    return true;
}

View attr(const Tag& tag, View name)
{
    for (const auto& pair : tag.attributes)
        if (pair.first == name) return trim(pair.second);
    return {};
}

bool smil(const Tag& tag, Track& track)
{
    track.target = tag.target;
    for (const auto& pair : tag.attributes)
    {
        View a = pair.first;
        if (a != "attributeName" && a != "dur" && a != "repeatCount" && a != "begin"
            && a != "from" && a != "to" && a != "values" && a != "type" && a != "path" && a != "rotate"
            && a != "calcMode" && a != "keySplines" && a != "id") return false;
    }
    if (attr(tag, "repeatCount") != "indefinite" || !seconds(attr(tag, "dur"), track.duration)
        || track.duration < 0.001) return false;
    auto begin = attr(tag, "begin");
    if (!begin.empty() && !seconds(begin, track.begin)) return false;
    auto mode = attr(tag, "calcMode");
    if (tag.name == "animateMotion")
    {
        auto rotate = attr(tag, "rotate");
        track.auto_rotate = rotate == "auto";
        return (rotate.empty() || track.auto_rotate) && (mode.empty() || mode == "paced")
            && trajectory(track, attr(tag, "path"));
    }
    track.attribute = attr(tag, "attributeName");
    auto& a = track.attribute;
    if (tag.name == "animateTransform" && a == "transform")
    {
        track.transform = attr(tag, "type");
        if (track.transform != "scale" && track.transform != "rotate" && track.transform != "translate")
            return false;
    }
    else if (tag.name != "animate" || (a != "d" && a != "x" && a != "y" && a != "cx"
        && a != "cy" && a != "r" && a != "opacity" && a != "fill-opacity")) return false;

    auto list = attr(tag, "values");
    if (!list.empty() && (!attr(tag, "from").empty() || !attr(tag, "to").empty())) return false;
    std::string endpoints;
    if (list.empty())
    {
        auto from = attr(tag, "from"), to = attr(tag, "to");
        if (from.empty() || to.empty() || from.size() + to.size() > 131072) return false;
        endpoints = std::string(from) + ";" + std::string(to);
        list = endpoints;
    }
    while (!list.empty())
    {
        auto item = take(list, ';');
        Key k;
        if (track.keys.size() >= 512) return false;
        if (a == "d")
        {
            if (!morph(track, item, k)) return false;
        }
        else
        {
            if (!numbers(item, k.values)) return false;
            auto n = k.values.size();
            if (n != 1 && (track.transform.empty() || n != (track.transform == "rotate" ? 3 : 2)))
                return false;
        }
        if (!track.keys.empty() && track.keys.front().values.size() != k.values.size()) return false;
        track.keys.push_back(std::move(k));
    }
    if (track.keys.size() < 2 || (!mode.empty() && mode != "linear" && mode != "spline")) return false;
    auto splines = attr(tag, "keySplines");
    for (size_t i = 0; i < track.keys.size(); ++i)
    {
        auto& k = track.keys[i];
        k.time = double(i) / (track.keys.size() - 1);
        if (mode == "spline" && i + 1 < track.keys.size() && !k.spline(take(splines, ';'))) return false;
    }
    return splines.empty();
}

// Intentionally limited CSS grammar: class rules and translateX/Y keyframes.
bool block(View& input, View& name, View& body)
{
    auto start = input.find('{');
    if (start == View::npos) return false;
    name = trim(input.substr(0, start));
    input.remove_prefix(start + 1);
    size_t depth = 1;
    for (size_t i = 0; i < input.size(); ++i)
    {
        if (input[i] == '{') ++depth;
        if (input[i] == '}' && --depth == 0)
        {
            body = trim(input.substr(0, i));
            input = trim(input.substr(i + 1));
            return !name.empty();
        }
    }
    return false;
}

bool function(View& value, View name)
{
    if (value.size() < name.size() + 2 || value.substr(0, name.size()) != name
        || value[name.size()] != '(' || value.back() != ')') return false;
    value = trim(value.substr(name.size() + 1, value.size() - name.size() - 2));
    return true;
}

bool keyframes(View body, std::vector<Key>& keys)
{
    while (!body.empty())
    {
        View offset, rules;
        if (!block(body, offset, rules) || keys.size() >= 512) return false;
        Key k;
        if (offset == "to") k.time = 1;
        else if (offset != "from")
        {
            if (!read_number(offset, k.time) || offset != "%") return false;
            k.time /= 100;
        }
        if (keys.empty() ? k.time != 0 : k.time <= keys.back().time) return false;
        while (!rules.empty())
        {
            auto value = take(rules, ';');
            auto prop = take(value, ':');
            if (prop == "transform")
            {
                bool y = function(value, "translateY");
                if (!y && !function(value, "translateX")) return false;
                double v;
                if (!read_number(value, v) || !(value == "px" || (value.empty() && v == 0))) return false;
                k.values = y ? Numbers{0, v} : Numbers{v, 0};
            }
            else if (prop == "animation-timing-function")
            {
                k.explicitTiming = true;
                if (value != "linear" && (!function(value, "cubic-bezier") || !k.spline(value)))
                    return false;
            }
            else return false;
        }
        if (k.values.empty()) return false;
        keys.push_back(std::move(k));
    }
    return keys.size() > 1 && keys.back().time == 1;
}

bool identifier(View name)
{
    return !name.empty() && name.size() <= 128 &&
        name.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-") == View::npos;
}

bool css(View input, lunasvg::Document& doc, std::vector<Track>& tracks)
{
    input = trim(input);
    std::map<View, std::vector<Key>> frames;
    std::map<View, View> rules;
    while (!input.empty())
    {
        View name, body;
        if (!block(input, name, body)) return false;
        if (name.substr(0, 10) == "@keyframes")
        {
            auto id = trim(name.substr(10));
            if (!identifier(id) || frames.size() >= 128 || !keyframes(body, frames[id])) return false;
            continue;
        }
        while (!body.empty())
        {
            auto value = take(body, ';');
            auto property = take(value, ':');
            if (property == "animation")
            {
                if (name.front() != '.' || !identifier(name.substr(1)) || rules.size() >= 128)
                    return false;
                rules[name] = value;
            }
            else if (property.substr(0, 9) == "animation") return false;
        }
    }
    if (!frames.empty() && rules.empty()) return false;
    size_t keyCount = 0;
    for (auto& rule : rules)
    {
        auto parts = rule.second;
        auto found = frames.find(take(parts, ' '));
        double duration;
        if (found == frames.end() || !seconds(take(parts, ' '), duration) || duration < 0.001)
            return false;
        bool linear = parts == "linear infinite";
        if (!linear && parts != "infinite") return false;
        auto targets = doc.querySelectorAll(std::string(rule.first));
        for (auto target : targets)
        {
            keyCount += found->second.size();
            if (tracks.size() >= 512 || keyCount > 32768) return false;
            Track track;
            track.target = target;
            track.attribute = "transform";
            track.transform = "translate";
            track.duration = duration;
            track.keys = found->second;
            if (!linear)
                for (auto& k : track.keys)
                    if (!k.explicitTiming) k.curve = {0.25, 0.1, 0.25, 1};
            tracks.push_back(std::move(track));
        }
    }
    return true;
}

class Player final : public NativeAnimation
{
public:
    bool load(PCWSTR path)
    {
        auto bytes = read_svg_source(path, 32 * 1024 * 1024);
        if (bytes.empty()) return false;
        View data(reinterpret_cast<const char*>(bytes.data()), bytes.size());
        if (data.substr(0, 3) == "\xEF\xBB\xBF") data.remove_prefix(3);
        SvgGuard guard;
        lunasvg::AnimationSource source;
        doc = lunasvg::Document::loadFromData(data.data(), data.size(), &source);
        if (!doc) return false;
        size_t budget = 1024 * 1024;
        for (auto& tag : source.tags)
        {
            if (tag.name == "set")
            {
                if (tag.attributes.size() != 2 || attr(tag, "attributeName") != "display"
                    || attr(tag, "to") != "none") return false;
                tag.target.setAttribute("display", "none");
                continue;
            }
            Track track;
            if (attr(tag, "values").size() > 1024 * 1024 || !smil(tag, track)) return false;
            auto size = track.keys.size() * (track.keys.front().values.size() + 8);
            if (size > budget) return false;
            budget -= size;
            tracks.push_back(std::move(track));
        }
        if (!css(source.css, *doc, tracks) || tracks.empty()) return false;
        // A single property cannot be animated by two tracks without composition.
        for (size_t i = 0; i < tracks.size(); ++i)
            for (size_t j = 0; j < i; ++j)
                if (tracks[i].target == tracks[j].target && tracks[i].attribute == tracks[j].attribute)
                    return false;
        for (auto& track : tracks) track.apply(0);
        return true;
    }

    lunasvg::Document* document() const override { return doc.get(); }
    bool paused() const override { return stopped; }
    void toggle() override
    {
        stopped = !stopped;
    }
    void advance(DWORD milliseconds) override
    {
        if (stopped) return;
        elapsed += milliseconds / 1000.0;
        SvgGuard guard;
        for (auto& track : tracks) track.apply(elapsed);
    }

private:
    std::unique_ptr<lunasvg::Document> doc;
    std::vector<Track> tracks;
    bool stopped = false;
    double elapsed = 0;
};
} // namespace

std::shared_ptr<NativeAnimation> NativeAnimation::open(PCWSTR path)
{
    try
    {
        auto player = std::make_shared<Player>();
        if (player->load(path)) return player;
    }
    catch (const std::bad_alloc&) {}
    return nullptr;
}
