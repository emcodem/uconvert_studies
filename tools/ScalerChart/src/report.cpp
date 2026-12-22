#include "report.hpp"

#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace sc {

const char* result_name(Result r) {
    switch (r) {
    case Result::Pass: return "pass";
    case Result::Fail: return "fail";
    case Result::Info: return "info";
    default: return "n/a";
    }
}

int result_code(Result r) {
    switch (r) {
    case Result::Pass: return 1;
    case Result::Fail: return 0;
    case Result::Info: return -1;
    default: return -2;
    }
}

const Value* Row::get(const std::string& k) const {
    for (const auto& kv : values) if (kv.first == k) return &kv.second;
    return nullptr;
}

std::string json_escape(const std::string& s) {
    std::string o;
    for (unsigned char c : s) {
        switch (c) {
        case '"': o += "\\\""; break;
        case '\\': o += "\\\\"; break;
        case '\n': o += "\\n"; break;
        case '\r': o += "\\r"; break;
        case '\t': o += "\\t"; break;
        default:
            if (c < 0x20) { char b[8]; std::snprintf(b, sizeof b, "\\u%04x", c); o += b; }
            else o += static_cast<char>(c);
        }
    }
    return o;
}

std::string fmt_num(double x, int decimals) {
    if (!std::isfinite(x)) return "null";
    char b[64];
    if (decimals >= 0) {
        std::snprintf(b, sizeof b, "%.*f", decimals, x);
        // trim trailing zeros but keep one decimal
        std::string s(b);
        if (s.find('.') != std::string::npos) {
            while (s.size() > 1 && s.back() == '0' && s[s.size() - 2] != '.') s.pop_back();
        }
        if (s == "-0.0") s = "0.0";
        return s;
    }
    std::snprintf(b, sizeof b, "%.10g", x);
    return b;
}

void JsonWriter::sep(const char* key) {
    if (!first_.back()) out_ += ",";
    first_.back() = false;
    out_ += "\n";
    out_.append(static_cast<size_t>(depth_) * 2, ' ');
    if (key) { out_ += "\""; out_ += json_escape(key); out_ += "\": "; }
}
void JsonWriter::begin_object(const char* key) {
    if (depth_ > 0 || !out_.empty()) sep(key);
    out_ += "{";
    first_.push_back(true);
    ++depth_;
}
void JsonWriter::end_object() {
    --depth_;
    first_.pop_back();
    out_ += "\n";
    out_.append(static_cast<size_t>(depth_) * 2, ' ');
    out_ += "}";
}
void JsonWriter::begin_array(const char* key) {
    sep(key);
    out_ += "[";
    first_.push_back(true);
    ++depth_;
}
void JsonWriter::end_array() {
    --depth_;
    first_.pop_back();
    out_ += "\n";
    out_.append(static_cast<size_t>(depth_) * 2, ' ');
    out_ += "]";
}
void JsonWriter::num(const char* key, double x, int decimals) { sep(key); out_ += fmt_num(x, decimals); }
void JsonWriter::arr(const char* key, const std::vector<double>& x, int decimals) {
    sep(key);
    out_ += "[";
    for (size_t i = 0; i < x.size(); ++i) { if (i) out_ += ", "; out_ += fmt_num(x[i], decimals); }
    out_ += "]";
}
void JsonWriter::str(const char* key, const std::string& s) { sep(key); out_ += "\"" + json_escape(s) + "\""; }
void JsonWriter::boolean(const char* key, bool b) { sep(key); out_ += b ? "true" : "false"; }
void JsonWriter::value(const char* key, const Value& v) {
    if (!v.text.empty()) str(key, v.text);
    else if (v.array) arr(key, v.v);
    else num(key, v.v.empty() ? std::nan("") : v.v[0]);
}

Row& Report::add(const std::string& id, const std::string& section, const std::string& title) {
    Row r;
    r.id = id; r.section = section; r.title = title;
    rows.push_back(r);
    return rows.back();
}
Row* Report::find(const std::string& id) {
    for (auto& r : rows) if (r.id == id) return &r;
    return nullptr;
}
const Row* Report::find(const std::string& id) const {
    for (const auto& r : rows) if (r.id == id) return &r;
    return nullptr;
}
int Report::count(Result res) const {
    int n = 0;
    for (const auto& r : rows) n += r.result == res;
    return n;
}
std::vector<std::string> Report::failed() const {
    std::vector<std::string> f;
    for (const auto& r : rows) if (r.result == Result::Fail) f.push_back(r.id);
    return f;
}

std::string Report::to_json() const {
    JsonWriter w;
    w.begin_object();
    w.str("tool", "ScalerAnalyze");
    w.str("format", "1");
    w.str("conversion", conversion);
    for (const auto& kv : info) w.str(kv.first.c_str(), kv.second);
    std::string s = w.text();
    // thresholds and prototype blocks are pre-serialised objects
    auto append_raw = [&](const char* key, const std::string& raw) {
        if (raw.empty()) return;
        s += ",\n  \"" + std::string(key) + "\": " + raw;
    };
    append_raw("thresholds", thresholds_json);
    JsonWriter r;
    r.begin_object();
    r.num("pass", count(Result::Pass));
    r.num("fail", count(Result::Fail));
    r.num("info", count(Result::Info));
    r.num("na", count(Result::NA));
    r.begin_array("failed");
    r.end_array();
    r.end_object();
    std::string summary = r.text();
    {
        // fill the failed list
        std::string list;
        for (const auto& id : failed()) list += (list.empty() ? "" : ", ") + std::string("\"") + id + "\"";
        const size_t p = summary.find('[');
        const size_t q = summary.find(']', p);
        summary = summary.substr(0, p + 1) + list + summary.substr(q);
    }
    append_raw("summary", summary);
    s += ",\n  \"rows\": [";
    for (size_t i = 0; i < rows.size(); ++i) {
        const Row& row = rows[i];
        JsonWriter rw;
        rw.begin_object();
        rw.str("id", row.id);
        rw.str("section", row.section);
        rw.str("title", row.title);
        rw.str("result", result_name(row.result));
        rw.str("rule", row.rule);
        if (!row.note.empty()) rw.str("note", row.note);
        rw.begin_object("values");
        for (const auto& kv : row.values) rw.value(kv.first.c_str(), kv.second);
        rw.end_object();
        rw.end_object();
        s += (i ? ",\n" : "\n") + rw.text();
    }
    s += "\n  ]";
    append_raw("prototype", prototype_json);
    s += "\n}\n";
    return s;
}

std::string Report::to_text() const {
    std::string s = "ScalerAnalyze report: " + conversion + "\n";
    for (const auto& kv : info) s += "  " + kv.first + ": " + kv.second + "\n";
    char b[256];
    std::snprintf(b, sizeof b, "pass %d, fail %d, info %d, n/a %d\n", count(Result::Pass), count(Result::Fail),
                  count(Result::Info), count(Result::NA));
    s += b;
    for (const auto& row : rows) {
        std::snprintf(b, sizeof b, "%-4s %-5s %-12s %s\n", row.id.c_str(), result_name(row.result), row.section.c_str(), row.title.c_str());
        s += b;
        for (const auto& kv : row.values) {
            s += "            " + kv.first + " = ";
            const Value& v = kv.second;
            if (!v.text.empty()) s += v.text;
            else if (v.array) {
                s += "[";
                for (size_t i = 0; i < v.v.size(); ++i) s += (i ? ", " : "") + fmt_num(v.v[i], 3);
                s += "]";
            } else s += fmt_num(v.v.empty() ? std::nan("") : v.v[0], 4);
            s += "\n";
        }
        if (!row.rule.empty()) s += "            rule: " + row.rule + "\n";
        if (!row.note.empty()) s += "            note: " + row.note + "\n";
    }
    return s;
}

// ---- JSON reader ----------------------------------------------------------------------------------------------

const Json* Json::find(const std::string& k) const {
    for (const auto& m : members) if (m.first == k) return &m.second;
    return nullptr;
}

namespace {
struct Parser {
    const char* p;
    const char* e;
    std::string err;
    void ws() { while (p < e && std::isspace(static_cast<unsigned char>(*p))) ++p; }
    bool lit(const char* s) {
        const size_t n = std::strlen(s);
        if (static_cast<size_t>(e - p) >= n && std::strncmp(p, s, n) == 0) { p += n; return true; }
        return false;
    }
    bool string(std::string& out) {
        if (p >= e || *p != '"') { err = "string expected"; return false; }
        ++p;
        while (p < e && *p != '"') {
            if (*p == '\\' && p + 1 < e) {
                ++p;
                switch (*p) {
                case 'n': out += '\n'; break;
                case 't': out += '\t'; break;
                case 'r': out += '\r'; break;
                case 'u': {
                    if (e - p < 5) { err = "bad escape"; return false; }
                    const unsigned v = static_cast<unsigned>(std::strtoul(std::string(p + 1, p + 5).c_str(), nullptr, 16));
                    if (v < 0x80) out += static_cast<char>(v);
                    else if (v < 0x800) { out += static_cast<char>(0xC0 | (v >> 6)); out += static_cast<char>(0x80 | (v & 0x3F)); }
                    else { out += static_cast<char>(0xE0 | (v >> 12)); out += static_cast<char>(0x80 | ((v >> 6) & 0x3F)); out += static_cast<char>(0x80 | (v & 0x3F)); }
                    p += 4;
                    break;
                }
                default: out += *p;
                }
                ++p;
            } else out += *p++;
        }
        if (p >= e) { err = "unterminated string"; return false; }
        ++p;
        return true;
    }
    bool value(Json& j) {
        ws();
        if (p >= e) { err = "unexpected end"; return false; }
        if (*p == '{') {
            ++p; j.kind = Json::Object; ws();
            if (p < e && *p == '}') { ++p; return true; }
            for (;;) {
                ws();
                std::string k;
                if (!string(k)) return false;
                ws();
                if (p >= e || *p != ':') { err = "':' expected"; return false; }
                ++p;
                Json v;
                if (!value(v)) return false;
                j.members.emplace_back(k, std::move(v));
                ws();
                if (p < e && *p == ',') { ++p; continue; }
                if (p < e && *p == '}') { ++p; return true; }
                err = "',' or '}' expected"; return false;
            }
        }
        if (*p == '[') {
            ++p; j.kind = Json::Array; ws();
            if (p < e && *p == ']') { ++p; return true; }
            for (;;) {
                Json v;
                if (!value(v)) return false;
                j.items.push_back(std::move(v));
                ws();
                if (p < e && *p == ',') { ++p; continue; }
                if (p < e && *p == ']') { ++p; return true; }
                err = "',' or ']' expected"; return false;
            }
        }
        if (*p == '"') { j.kind = Json::String; return string(j.str); }
        if (lit("true")) { j.kind = Json::Bool; j.boolean = true; return true; }
        if (lit("false")) { j.kind = Json::Bool; j.boolean = false; return true; }
        if (lit("null")) { j.kind = Json::Null; return true; }
        char* end = nullptr;
        const double d = std::strtod(p, &end);
        if (end == p) { err = "value expected"; return false; }
        j.kind = Json::Number; j.number = d; p = end;
        return true;
    }
};
} // namespace

bool parse_json(const std::string& text, Json& out, std::string& err) {
    Parser ps{text.data(), text.data() + text.size(), {}};
    if (!ps.value(out)) { err = ps.err; return false; }
    return true;
}

} // namespace sc
