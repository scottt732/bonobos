#include "a2ui_functions.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <string_view>
#include "../numbers.hpp"
#include "a2ui_pattern.hpp"
#include "a2ui_words.hpp"

namespace arx::a2ui {

using Is = JsonValue::Kind;

const JsonValue &Arguments::operator[](const char *name) const
{
    static const JsonValue nothing;
    for (const auto &[key, value] : all) {
        if (key == name) {
            return value;
        }
    }
    return nothing;
}

static JsonValue verdict(bool valid, const char *message, const JsonValue *limit = nullptr)
{
    JsonValue all = JsonValue::object();
    all.add("valid", valid);
    if (!valid) {
        all.add("message", filled(message, {{"n", limit ? number_as_text(limit->number) : std::string()}}));
    }
    return all;
}

static std::string bad_argument(const char *function, const char *name, const char *what)
{
    return filled(wrong::ARGUMENT, {{"name", name}, {"function", function}, {"what", what}});
}

// --- Dates --------------------------------------------------------------------------------------------------------

namespace {
struct Moment {
    int year = 0, month = 0, day = 0, hour = 0, minute = 0, second = 0;
};
}

static int days_of(int year, int month)
{
    const bool leap = (year % 4 == 0 && year % 100 != 0) || year % 400 == 0;
    return month == 2 ? 28 + leap : month == 4 || month == 6 || month == 9 || month == 11 ? 30 : 31;
}

static int weekday(int year, int month, int day)            // 0 is Sunday
{
    static constexpr int SHIFT[] = {0, 3, 2, 5, 0, 3, 5, 1, 4, 6, 2, 4};
    year += 400 - (month < 3);
    return (year + year / 4 - year / 100 + year / 400 + SHIFT[month - 1] + day) % 7;
}

static bool read_moment(const JsonValue &value, Moment &to)
{
    if (value.is(Is::Number)) {
        if (!(std::fabs(value.number) <= 8.64e15)) {
            return false;
        }
        const int64_t ms = static_cast<int64_t>(value.number), seconds = ms / 1000 - (ms % 1000 < 0), days = seconds / 86400 - (seconds % 86400 < 0);
        const int rest = static_cast<int>(seconds - days * 86400);
        // Days since 1970 to a date, by eras of 400 years that begin in March
        const int64_t shifted = days + 719468, era = (shifted >= 0 ? shifted : shifted - 146096) / 146097;
        const int in_era = static_cast<int>(shifted - era * 146097), years = (in_era - in_era / 1460 + in_era / 36524 - in_era / 146096) / 365, in_year = in_era - (365 * years + years / 4 - years / 100), part = (5 * in_year + 2) / 153;
        const int64_t year = years + era * 400 + (part >= 10);
        if (year < 0 || year > 9999) {
            return false;
        }
        to = {static_cast<int>(year), part < 10 ? part + 3 : part - 9, in_year - (153 * part + 2) / 5 + 1, rest / 3600, rest / 60 % 60, rest % 60};
        return true;
    }
    if (!value.is(Is::Text)) {
        return false;
    }
    const std::string &text = value.text;
    size_t at = 0;
    const auto digits = [&](int count, int &number) {
        number = 0;
        for (; count > 0 && at < text.size() && text[at] >= '0' && text[at] <= '9'; count--, at++) {
            number = number * 10 + (text[at] - '0');
        }
        return count == 0;
    };
    const auto one = [&](const char *any) {
        const bool is = at < text.size() && std::string_view(any).find(text[at]) != std::string_view::npos;
        at += is;
        return is;
    };
    if (!digits(4, to.year) || !one("-") || !digits(2, to.month) || !one("-") || !digits(2, to.day)) {
        return false;
    }
    if (at < text.size()) {
        if (!one("T ") || !digits(2, to.hour) || !one(":") || !digits(2, to.minute)) {
            return false;
        }
        if (one(":")) {
            if (!digits(2, to.second)) {
                return false;
            }
            if (one(".")) {
                const size_t from = at;
                while (at < text.size() && text[at] >= '0' && text[at] <= '9') {
                    at++;
                }
                if (at == from) {
                    return false;
                }
            }
        }
        int zone = 0;
        if (!one("Z") && one("+-") && (!digits(2, zone) || (one(":"), !digits(2, zone)))) {
            return false;
        }
    }
    return at == text.size() && to.month >= 1 && to.month <= 12 && to.day >= 1 && to.day <= days_of(to.year, to.month) && to.hour < 24 && to.minute < 60 && to.second < 60;
}

static std::string format_date(const Moment &is, const std::string &format)
{
    static const char *const MONTHS[] = {"January", "February", "March", "April", "May", "June", "July", "August", "September", "October", "November", "December"};
    static const char *const DAYS[] = {"Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday"};
    static const char *const PARTS[] = {"YYYY", "YY", "yyyy", "yy", "MMMM", "MMM", "MM", "M", "EEEE", "E", "dd", "d", "HH", "H", "hh", "h", "mm", "ss", "a"};
    const std::string month = MONTHS[is.month - 1], day = DAYS[weekday(is.year, is.month, is.day)];
    const int twelve = is.hour % 12 ? is.hour % 12 : 12;
    std::string all;
    for (size_t at = 0; at < format.size();) {
        if (format[at] == '\'') {
            // To the last quote that can end it: two in it are one of them
            std::string words, best;
            size_t end = 0;
            for (size_t i = at + 1; i < format.size(); i++) {
                if (format[i] == '\'') {
                    end = i, best = words;
                    if (i + 1 >= format.size() || format[i + 1] != '\'') {
                        break;
                    }
                    i++;
                }
                words += format[i];
            }
            all += end == 0 ? "'" : end == at + 1 ? "'" : best;
            at = end == 0 ? at + 1 : end + 1;
            continue;
        }
        const auto part = std::find_if(std::begin(PARTS), std::end(PARTS), [&](const char *one) { return format.compare(at, strlen(one), one) == 0; });
        if (part == std::end(PARTS)) {
            all += format[at++];
            continue;
        }
        const std::string is_part = *part;
        const int width = is_part.size() == 1 ? 1 : 2;
        switch (is_part[0]) {
        case 'Y':
        case 'y': all += is_part.size() == 4 ? digits(is.year, 4) : digits(is.year % 100, 2); break;
        case 'M': all += is_part.size() == 4 ? month : is_part.size() == 3 ? month.substr(0, 3) : digits(is.month, width); break;
        case 'E': all += is_part.size() == 4 ? day : day.substr(0, 3); break;
        case 'd': all += digits(is.day, width); break;
        case 'H': all += digits(is.hour, width); break;
        case 'h': all += digits(twelve, width); break;
        case 'm': all += digits(is.minute, 2); break;
        case 's': all += digits(is.second, 2); break;
        default: all += is.hour < 12 ? "AM" : "PM"; break;
        }
        at += is_part.size();
    }
    return all;
}

// --- Numbers ------------------------------------------------------------------------------------------------------

// So many digits after the point, or up to `most` without zeros at the end. From the middle away from 0, by the number as it is written
static std::string format_digits(double number, int least, int most, bool grouping)
{
    Digits is = digits_of(number);
    std::string all = is.digits;
    int point = is.point;
    if (point < 1) {
        all.insert(0, static_cast<size_t>(1 - point), '0');
        point = 1;
    }
    const size_t keep = static_cast<size_t>(point + most);
    if (all.size() > keep) {
        const bool up = all[keep] >= '5';
        all.resize(keep);
        for (size_t i = keep; up && i-- > 0;) {
            if (all[i] != '9') {
                all[i]++;
                break;
            }
            all[i] = '0';
            if (i == 0) {
                all.insert(all.begin(), '1');
                point++;
            }
        }
    }
    all.resize(std::max(all.size(), static_cast<size_t>(point + least)), '0');
    std::string after = all.substr(static_cast<size_t>(point)), text;
    while (static_cast<int>(after.size()) > least && after.back() == '0') {
        after.pop_back();
    }
    for (int i = 0; i < point; i++) {
        text += grouping && i > 0 && (point - i) % 3 == 0 ? "," : "";
        text += all[static_cast<size_t>(i)];
    }
    return text + (after.empty() ? "" : "." + after);
}

namespace {
struct Currency {
    const char *code, *sign;
};
}
static const Currency SIGNS[] = {{"USD", "$"}, {"EUR", "€"}, {"GBP", "£"}, {"JPY", "¥"}, {"INR", "₹"}, {"CNY", "CN¥"}, {"KRW", "₩"}, {"AUD", "A$"}, {"BRL", "R$"}, {"CAD", "CA$"}, {"HKD", "HK$"}, {"ILS", "₪"}, {"MXN", "MX$"}, {"NZD", "NZ$"},
                                 {"PHP", "₱"}, {"TWD", "NT$"}, {"VND", "₫"}, {"XCD", "EC$"}, {"XAF", "FCFA"}, {"XOF", "F\u202FCFA"}, {"XPF", "CFPF"}};
// How many digits ISO 4217 has after the point, where it isn't two
static constexpr std::string_view NONE = "BIF CLP DJF GNF ISK JPY KMF KRW PYG RWF UGX UYI VND VUV XAF XOF XPF", THREE = "BHD IQD JOD KWD LYD OMR TND", FOUR = "CLF UYW";

static bool format_number(const Arguments &given, bool money, JsonValue &to, std::string &why)
{
    const char *const of = money ? "formatCurrency" : "formatNumber";
    const std::optional<double> value = as_number(given["value"]);
    if (!value) {
        why = bad_argument(of, "value", what::NUMBER);
        return false;
    }
    std::optional<double> decimals;
    if (!given["decimals"].is(Is::Null)) {
        decimals = as_number(given["decimals"]);
        if (!decimals || *decimals < 0 || *decimals > 20 || *decimals != std::floor(*decimals)) {
            why = bad_argument(of, "decimals", what::DIGITS);
            return false;
        }
    }
    const bool grouping = given["grouping"].is(Is::Null) || is_yes(given["grouping"]);
    if (!money) {
        const std::string text = format_digits(*value, static_cast<int>(decimals.value_or(0)), static_cast<int>(decimals.value_or(3)), grouping);
        to = (std::signbit(*value) ? "-" : "") + text;
        return true;
    }
    std::string code = as_text(given["currency"]);
    for (char &letter : code) {
        letter = letter >= 'a' && letter <= 'z' ? static_cast<char>(letter - 32) : letter;
    }
    if (code.size() != 3 || !std::all_of(code.begin(), code.end(), [](char letter) { return letter >= 'A' && letter <= 'Z'; })) {
        why = bad_argument(of, "currency", what::CURRENCY);
        return false;
    }
    const int digits = decimals ? static_cast<int>(*decimals) : NONE.find(code) != std::string::npos ? 0 : THREE.find(code) != std::string::npos ? 3 : FOUR.find(code) != std::string::npos ? 4 : 2;
    const auto known = std::find_if(std::begin(SIGNS), std::end(SIGNS), [&](const Currency &one) { return code == one.code; });
    const std::string sign = known == std::end(SIGNS) ? code : known->sign;
    const bool is_word = sign.back() >= 'A' && sign.back() <= 'Z';
    to = (std::signbit(*value) ? "-" : "") + sign + (is_word ? "\u00A0" : "") + format_digits(*value, digits, digits, grouping);
    return true;
}

// --- All of them --------------------------------------------------------------------------------------------------

bool is_email(const std::string &text, Room &room)
{
    return letters_in(text) <= room.matched && look_for(EMAIL, text, room.work) == Match::Found;
}

bool work_out(const std::string &name, const Arguments &given, Room &room, JsonValue &to, std::string &why)
{
    const JsonValue &value = given["value"], &least = given["min"], &most = given["max"];
    if (name == "required") {
        to = verdict(!(value.is(Is::Null) || (value.is(Is::Text) && value.text.empty()) || (value.is(Is::List) && value.items.empty())), word::REQUIRED);
    } else if (name == "email") {
        to = verdict(value.is(Is::Text) && is_email(value.text, room), word::EMAIL);
    } else if (name == "regex") {
        const std::string pattern = as_text(given["pattern"]), text = as_text(value);
        const bool fits = letters_in(text) <= room.matched;
        const Match found = letters_in(pattern) > room.pattern ? Match::BadPattern : look_for(pattern, fits ? text : std::string(), room.work);
        if (found == Match::BadPattern || found == Match::TooMuch) {
            why = wrong::BAD_PATTERN;
            return false;
        }
        to = verdict(fits && found == Match::Found, word::PATTERN);
    } else if (name == "length") {
        const int count = value.is(Is::Text) ? letters_in(value.text) : static_cast<int>(value.items.size());
        const bool few = least.is(Is::Number) && count < least.number, many = most.is(Is::Number) && count > most.number;
        to = few ? verdict(false, word::SHORTEST, &least) : verdict(!many, word::LONGEST, &most);
    } else if (name == "numeric") {
        const std::optional<double> number = as_number(value);
        const bool low = number && least.is(Is::Number) && *number < least.number, high = number && most.is(Is::Number) && *number > most.number;
        to = !number ? verdict(false, word::NUMBER) : low ? verdict(false, word::LEAST, &least) : verdict(!high, word::MOST, &most);
    } else if (name == "and" || name == "or") {
        const JsonValue &all = given["values"];
        if (!all.is(Is::List)) {            // Only a template can say that
            why = bad_argument(name.c_str(), "values", what::LIST);
            return false;
        }
        to = name == "and" ? std::all_of(all.items.begin(), all.items.end(), is_yes) : std::any_of(all.items.begin(), all.items.end(), is_yes);
    } else if (name == "not") {
        to = !is_yes(value);
    } else if (name == "formatNumber" || name == "formatCurrency") {
        return format_number(given, name == "formatCurrency", to, why);
    } else if (name == "formatDate") {
        Moment at;
        if (!read_moment(value, at)) {
            why = wrong::DATE;              // Without what it is: that may be what a person typed
            return false;
        }
        to = format_date(at, as_text(given["format"]));
    } else if (name == "pluralize") {
        const std::optional<double> count = as_number(value);
        if (!count) {
            why = bad_argument("pluralize", "value", what::NUMBER);
            return false;
        }
        const JsonValue *said = *count == 0 ? &given["zero"] : *count == 1 ? &given["one"] : *count == 2 ? &given["two"] : &given["other"];
        to = as_text(said->is(Is::Null) ? given["other"] : *said);
    } else {
        why = filled(wrong::NO_FUNCTION, {{"name", name}});
        return false;
    }
    return true;
}

// --- Expressions --------------------------------------------------------------------------------------------------

namespace {

class Template {
public:
    Template(const std::string &text, int deepest) : _text(text), _deepest(deepest) {}

    bool read(std::vector<Expression> &to)
    {
        std::string words;
        const auto end = [&] {
            if (!words.empty()) {
                to.push_back({Expression::Said, JsonValue(std::exchange(words, {}))});
            }
        };
        while (_at < _text.size()) {
            if (next_is("\\${")) {
                words += "${";
                _at += 3;
            } else if (next_is("${")) {
                end();
                _at += 2;
                to.emplace_back();
                if (!expression(to.back(), 0) || !expect('}')) {
                    return false;
                }
            } else {
                words += _text[_at++];
            }
        }
        end();
        return true;
    }

private:
    char now() const { return _at < _text.size() ? _text[_at] : '\0'; }
    bool next_is(const char *what) const { return _text.compare(_at, strlen(what), what) == 0; }
    static bool is_space(char letter) { return letter == ' ' || (letter >= 9 && letter <= 13); }
    void skip()
    {
        while (_at < _text.size() && is_space(now())) {
            _at++;
        }
    }
    bool expect(char what)
    {
        skip();
        if (_at >= _text.size() || now() != what) {
            return false;
        }
        _at++;
        return true;
    }
    std::string name() const
    {
        size_t end = _at + (now() == '@');
        const size_t from = end;
        const auto is_letter = [&](char one) { return one == '_' || (one >= 'a' && one <= 'z') || (one >= 'A' && one <= 'Z') || static_cast<unsigned char>(one) >= 0x80 || (end > from && one >= '0' && one <= '9'); };
        while (end < _text.size() && is_letter(_text[end])) {
            end++;
        }
        return end > from ? _text.substr(_at, end - _at) : std::string();
    }
    bool expression(Expression &to, int depth)
    {
        if (depth > _deepest) {
            return false;
        }
        skip();
        if (next_is("${")) {
            _at += 2;
            return expression(to, depth + 1) && expect('}');
        }
        if (now() == '\'' || now() == '"') {
            const char quote = _text[_at++];
            to.value = JsonValue("");
            while (now() != quote || _at >= _text.size()) {
                _at += now() == '\\';
                if (_at >= _text.size()) {
                    return false;
                }
                to.value.text += _text[_at++];
            }
            _at++;
            return true;
        }
        const std::string called = name();
        if (!called.empty() && _at + called.size() < _text.size() && _text[_at + called.size()] == '(') {
            _at += called.size() + 1;
            to.is = Expression::Call, to.name = called;
            skip();
            while (now() != ')') {
                skip();
                const std::string arg = name();
                if (arg.empty() || arg[0] == '@') {
                    return false;
                }
                _at += arg.size();
                Expression value;
                if (!expect(':') || !expression(value, depth + 1)) {
                    return false;
                }
                const auto there = std::find_if(to.args.begin(), to.args.end(), [&](const auto &one) { return one.first == arg; });
                if (there != to.args.end()) {
                    there->second = std::move(value);
                } else {
                    to.args.emplace_back(arg, std::move(value));
                }
                skip();
                if (now() == ',') {
                    _at++;
                } else if (now() != ')') {
                    return false;
                }
            }
            _at++;
            return true;
        }
        std::string word;
        while (_at < _text.size() && !is_space(now()) && std::string_view(",(){}'\"$:").find(now()) == std::string_view::npos) {
            word += _text[_at++];
        }
        if (word.empty()) {
            return false;
        }
        if (const std::optional<double> number = as_number(JsonValue(word))) {
            to.value = JsonValue(*number);
        } else if (word == "true" || word == "false") {
            to.value = JsonValue(word == "true");
        } else if (word != "null") {
            to.is = Expression::Path, to.name = word;
        }
        return true;
    }

    const std::string &_text;
    size_t _at = 0;
    const int _deepest;
};

} // namespace

bool read_template(const std::string &text, int deepest, std::vector<Expression> &to)
{
    return Template(text, deepest).read(to);
}

} // namespace arx::a2ui
