// Measurement report: one row per checklist item, with its numbers, rule and result; JSON and text output;
// a minimal JSON reader for comparing two reports.
#pragma once
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace sc {

enum class Result { Pass, Fail, Info, NA };
const char* result_name(Result r);
int result_code(Result r);    // frame properties: 1 pass, 0 fail, -1 info, -2 n/a

struct Value {
    std::vector<double> v;
    bool array = false;
    std::string text;            // non-empty: a string value
    static Value num(double x) { Value a; a.v = {x}; return a; }
    static Value arr(std::vector<double> x) { Value a; a.v = std::move(x); a.array = true; return a; }
    static Value str(std::string s) { Value a; a.text = std::move(s); return a; }
};

struct Row {
    std::string id, section, title, rule, note;
    Result result = Result::NA;
    std::vector<std::pair<std::string, Value>> values;
    Row& set(const std::string& k, const Value& v) { values.emplace_back(k, v); return *this; }
    Row& num(const std::string& k, double x) { return set(k, Value::num(x)); }
    Row& arr(const std::string& k, std::vector<double> x) { return set(k, Value::arr(std::move(x))); }
    const Value* get(const std::string& k) const;
};

// A JSON tree (enough for our own reports).
struct Json {
    enum Kind { Null, Bool, Number, String, Array, Object } kind = Null;
    double number = 0;
    bool boolean = false;
    std::string str;
    std::vector<Json> items;
    std::vector<std::pair<std::string, Json>> members;
    const Json* find(const std::string& k) const;
};
bool parse_json(const std::string& text, Json& out, std::string& err);

// Ordered key / value writer.
class JsonWriter {
public:
    void begin_object(const char* key = nullptr);
    void end_object();
    void begin_array(const char* key = nullptr);
    void end_array();
    void num(const char* key, double x, int decimals = -1);
    void arr(const char* key, const std::vector<double>& x, int decimals = -1);
    void str(const char* key, const std::string& s);
    void boolean(const char* key, bool b);
    void value(const char* key, const Value& v);
    const std::string& text() const { return out_; }

private:
    std::string out_;
    std::vector<bool> first_{true};
    int depth_ = 0;
    void sep(const char* key);
};
std::string json_escape(const std::string& s);
std::string fmt_num(double x, int decimals = -1);

struct Report {
    std::vector<Row> rows;
    std::string conversion;
    std::map<std::string, std::string> info;            // chart / output description (written as strings)
    std::string prototype_json;                         // compatibility block, already serialised
    std::string thresholds_json;
    Row& add(const std::string& id, const std::string& section, const std::string& title);
    Row* find(const std::string& id);
    const Row* find(const std::string& id) const;
    int count(Result r) const;
    std::vector<std::string> failed() const;
    std::string to_json() const;
    std::string to_text() const;
};

} // namespace sc
