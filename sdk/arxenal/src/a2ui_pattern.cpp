#include "a2ui_pattern.hpp"

#include <algorithm>
#include <cstring>
#include <map>
#include <string_view>
#include <utility>
#include <vector>

namespace arx::a2ui {

namespace {

using Code = uint32_t;
constexpr Code LAST = 0x10FFFF;
constexpr int DEEPEST = 12, EVER = -1;          // Brackets in brackets. A task on a chip has little stack

std::vector<Code> codes_of(const std::string &text)
{
    std::vector<Code> all;
    for (size_t i = 0; i < text.size();) {
        const auto byte = [&](size_t at) { return at < text.size() ? static_cast<unsigned char>(text[at]) : 0u; };
        const Code first = byte(i);
        const size_t more = first >= 0xF0 ? 3 : first >= 0xE0 ? 2 : first >= 0xC0 ? 1 : 0;
        Code code = more ? first & (0x3Fu >> more) : first;
        for (size_t n = 1; n <= more; n++) {
            code = code << 6 | (byte(i + n) & 63);
        }
        all.push_back(code);
        i += more + 1;
    }
    return all;
}

// Letters as ranges, in order and apart
using Set = std::vector<std::pair<Code, Code>>;
void tidy(Set &set)
{
    std::sort(set.begin(), set.end());
    Set all;
    for (const auto &one : set) {
        if (!all.empty() && one.first <= all.back().second + 1) {
            all.back().second = std::max(all.back().second, one.second);
        } else {
            all.push_back(one);
        }
    }
    set = std::move(all);
}
Set all_but(Set set)
{
    tidy(set);
    Set others;
    Code from = 0;
    for (const auto &[a, b] : set) {
        if (a > from) {
            others.push_back({from, a - 1});
        }
        from = b + 1;
    }
    if (from <= LAST) {
        others.push_back({from, LAST});
    }
    return others;
}
bool has(const Set &set, Code code)
{
    for (const auto &[a, b] : set) {
        if (code <= b) {
            return code >= a;
        }
    }
    return false;
}
const Set DIGITS = {{'0', '9'}}, WORD = {{'0', '9'}, {'A', 'Z'}, {'_', '_'}, {'a', 'z'}}, LINE_ENDS = {{10, 10}, {13, 13}, {0x2028, 0x2029}};
const Set SPACES = {{9, 13}, {32, 32}, {0xA0, 0xA0}, {0x1680, 0x1680}, {0x2000, 0x200A}, {0x2028, 0x2029}, {0x202F, 0x202F}, {0x205F, 0x205F}, {0x3000, 0x3000}, {0xFEFF, 0xFEFF}};

struct Node {
    enum Is : uint8_t { Letter, All, One, Times, Start, End, Edge, NoEdge, Ahead, NotAhead } is = All;
    Set set{};
    std::vector<Node> of{};
    int least = 0, most = 0;
    int parts = 1;                          // Of a letter or a class, as many as are written: what looking at it counts
};

// Reads it into a tree. Once something is wrong nothing goes on
class Reader {
public:
    explicit Reader(const std::string &pattern) : _all(codes_of(pattern)) {}
    bool read(Node &to)
    {
        either(to, false, 0);
        return !_bad && _at == _all.size();
    }

private:
    Code now(size_t after = 0) const { return _at + after < _all.size() ? _all[_at + after] : LAST + 1; }
    bool take(const char *what)
    {
        const size_t count = strlen(what);
        for (size_t i = 0; i < count; i++) {
            if (now(i) != static_cast<Code>(what[i])) {
                return false;
            }
        }
        _at += count;
        return true;
    }
    Code next()
    {
        const Code one = now();
        _bad = _bad || one > LAST;
        _at += one <= LAST;
        return one;
    }

    // Each puts what it reads into `to`, as nothing of it should lie on the stack while brackets are read that are in others
    void either(Node &to, bool ahead, int depth)
    {
        to.is = Node::One;
        _bad = _bad || depth > DEEPEST;
        do {
            to.of.emplace_back();
            row(to.of.back(), ahead, depth);
        } while (!_bad && take("|"));
        if (to.of.size() == 1) {
            to.is = Node::All;                          // Of one
        }
    }
    void row(Node &to, bool ahead, int depth)
    {
        while (!_bad && now() <= LAST && now() != '|' && now() != ')') {
            to.of.emplace_back();
            Node &one = to.of.back();
            single(one, ahead, depth);
            int least = 0, most = 0;
            if (!_bad && count(least, most)) {
                take("?");                              // Whether it takes few or many only matters for what was matched, and nobody asks that
                _bad = _bad || one.is >= Node::Start;   // Nothing to count
                counted(one, least, most);
            }
        }
    }
    [[gnu::noinline]] static void counted(Node &one, int least, int most)
    {
        std::vector<Node> inside;
        inside.push_back(std::move(one));
        one = Node();
        one.is = Node::Times, one.least = least, one.most = most;
        one.of = std::move(inside);
    }
    bool count(int &least, int &most)
    {
        least = 0, most = EVER;
        if (take("*")) {
            return true;
        }
        if (take("+")) {
            least = 1;
            return true;
        }
        if (take("?")) {
            most = 1;
            return true;
        }
        if (!take("{")) {
            return false;
        }
        least = most = number();
        if (take(",")) {
            most = now() == '}' ? EVER : number();
        }
        _bad = _bad || !take("}") || (most != EVER && most < least);
        return true;
    }
    int number()
    {
        int all = 0;
        _bad = _bad || now() < '0' || now() > '9';
        while (!_bad && now() >= '0' && now() <= '9') {
            all = all * 10 + static_cast<int>(next() - '0');
            _bad = _bad || all > MOST_STEPS;
        }
        return all;
    }
    static void letter(Node &to, Set set, int parts = 1)
    {
        to.is = Node::Letter;
        to.set = std::move(set);
        to.parts = parts;
    }
    void single(Node &to, bool ahead, int depth)
    {
        const Code code = next();
        if (code == '(') {
            group(to, ahead, depth);
        } else {
            alone(to, code);
        }
    }
    [[gnu::noinline]] void alone(Node &to, Code code)
    {
        Code one;
        switch (code) {
        case '.': letter(to, all_but(LINE_ENDS)); break;
        case '^': to.is = Node::Start; break;
        case '$': to.is = Node::End; break;
        case '[': {
            int parts = 0;
            Set all = set(parts);
            letter(to, std::move(all), parts);
            break;
        }
        case '\\':
            if (take("b")) {
                to.is = Node::Edge;
            } else if (take("B")) {
                to.is = Node::NoEdge;
            } else {
                letter(to, escaped(false, one));
            }
            break;
        case '*':
        case '+':
        case '?':
        case '{':
        case '}':
        case ']': _bad = true; break;
        default: letter(to, {{code, code}});
        }
    }
    void group(Node &to, bool ahead, int depth)
    {
        const bool is = take("?="), isnt = !is && take("?!");
        _bad = _bad || ((is || isnt) && ahead);         // One look ahead in another
        if (!is && !isnt && !take("?:") && now() == '?') {
            _bad = true;
        }
        to.is = is ? Node::Ahead : isnt ? Node::NotAhead : Node::All;       // (^)* is a group and can be counted, where ^* can't
        to.of.emplace_back();
        if (!_bad) {
            either(to.of.back(), ahead || is || isnt, depth + 1);
        }
        _bad = _bad || !take(")");
    }
    // After a backslash. `one`: the letter that it is, or more than LAST for a class of them
    Set escaped(bool in_set, Code &one)
    {
        const Code code = next();
        one = LAST + 1;
        switch (code) {
        case 'd': return DIGITS;
        case 'D': return all_but(DIGITS);
        case 'w': return WORD;
        case 'W': return all_but(WORD);
        case 's': return SPACES;
        case 'S': return all_but(SPACES);
        case 't': one = 9; break;
        case 'n': one = 10; break;
        case 'v': one = 11; break;
        case 'f': one = 12; break;
        case 'r': one = 13; break;
        case 'x': one = hex(2); break;
        case 'u':
            if (take("{")) {
                int count = 0;
                one = 0;
                for (; !_bad && now() != '}'; count++) {
                    one = one * 16 + hex(1);
                    _bad = _bad || one > LAST;
                }
                _bad = _bad || !take("}") || count == 0;
            } else {
                one = hex(4);
            }
            break;
        case '0':
            one = 0;
            _bad = _bad || (now() >= '0' && now() <= '9');
            break;
        default:
            one = in_set && code == 'b' ? 8 : code;
            _bad = _bad || !(one == 8 || (code < 128 && code && std::string_view("^$\\.*+?()[]{}|/").find(static_cast<char>(code)) != std::string_view::npos) || (in_set && code == '-'));
        }
        return {{one, one}};
    }
    Code hex(int count)
    {
        Code all = 0;
        for (int i = 0; i < count && !_bad; i++) {
            const Code code = next(), digit = code >= '0' && code <= '9' ? code - '0' : code >= 'a' && code <= 'f' ? code - 'a' + 10 : code >= 'A' && code <= 'F' ? code - 'A' + 10 : 16;
            _bad = _bad || digit > 15;
            all = all * 16 + digit;
        }
        return all;
    }
    Set set(int &parts)
    {
        const bool none = take("^");
        Set all;
        const auto one = [&](Code &code) -> Set {
            code = next();
            if (code == '\\') {
                return escaped(true, code);
            }
            return {{code, code}};
        };
        while (!_bad && !take("]")) {
            Code from, to;
            const Set first = one(from);
            parts++;                                    // A letter, a range or one such as \d, whatever lies in another
            if (now() == '-' && now(1) != ']') {
                next();
                one(to);
                _bad = _bad || from > LAST || to > LAST || to < from;
                all.push_back({from, to});
            } else {
                all.insert(all.end(), first.begin(), first.end());
            }
        }
        tidy(all);
        return none ? all_but(std::move(all)) : all;
    }

    const std::vector<Code> _all;
    size_t _at = 0;
    bool _bad = false;
};

// It matches nothing, however often it is counted
bool is_nothing(const Node &node)
{
    return (node.is == Node::All && std::all_of(node.of.begin(), node.of.end(), is_nothing)) || (node.is == Node::Times && (node.most == 0 || is_nothing(node.of[0])));
}

struct Step {
    enum Is : uint8_t { Done, Letter, Both, Place, Ahead, NotAhead } is = Done;
    Node::Is place = Node::Start;
    uint16_t to = 0, other = 0;             // `other`: of Both the second way, of Ahead the one that it is
    const Set *set = nullptr;
    int parts = 0;
};

// The steps through a text. `back`: from its end to its beginning, which is how what looks ahead is found
struct Steps {
    std::vector<Step> all{Step()};              // The first is the end of it
    int start = 0;
    bool back = false;
    std::vector<Steps> ahead{};
};

class Layer {
public:
    explicit Layer(int &count) : _count(count) {}
    // Lays it before the step `to`, and gives where it begins. -1: it is too long
    int lay(Steps &in, const Node &node, int to)
    {
        if (is_nothing(node)) {
            return to;
        }
        switch (node.is) {
        case Node::Letter: return add(in, {Step::Letter, {}, static_cast<uint16_t>(to), 0, &node.set, node.parts});
        case Node::All:
            for (size_t i = 0; i < node.of.size() && to >= 0; i++) {
                to = lay(in, in.back ? node.of[i] : node.of[node.of.size() - 1 - i], to);
            }
            return to;
        case Node::One: {
            int all = -1;
            for (const Node &one : node.of) {
                const int first = lay(in, one, to);
                all = first < 0 ? -1 : all < 0 ? first : add(in, {Step::Both, {}, static_cast<uint16_t>(all), static_cast<uint16_t>(first)});
                if (all < 0) {
                    return -1;
                }
            }
            return all;
        }
        case Node::Times: {
            const Node &one = node.of[0];
            const int end = to;
            if (node.most == EVER) {
                const int around = add(in, {Step::Both, {}, 0, static_cast<uint16_t>(to)});
                const int first = around < 0 ? -1 : lay(in, one, around);
                if (first < 0) {
                    return -1;
                }
                in.all[static_cast<size_t>(around)].to = static_cast<uint16_t>(first);
                to = around;
            }
            for (int i = node.least; i < node.most && to >= 0; i++) {
                const int first = lay(in, one, to);
                to = first < 0 ? -1 : add(in, {Step::Both, {}, static_cast<uint16_t>(first), static_cast<uint16_t>(end)});
            }
            for (int i = 0; i < node.least && to >= 0; i++) {
                to = lay(in, one, to);
            }
            return to;
        }
        case Node::Ahead:
        case Node::NotAhead: {
            auto one = _ahead.find(&node);          // Once for all copies that a count makes of it
            if (one == _ahead.end()) {
                Steps inside;
                inside.back = true;
                inside.start = lay(inside, node.of[0], 0);
                if (inside.start < 0) {
                    return -1;
                }
                in.ahead.push_back(std::move(inside));
                one = _ahead.emplace(&node, static_cast<uint16_t>(in.ahead.size() - 1)).first;
            }
            return add(in, {node.is == Node::Ahead ? Step::Ahead : Step::NotAhead, {}, static_cast<uint16_t>(to), one->second, nullptr, 0});
        }
        default: return add(in, {Step::Place, node.is, static_cast<uint16_t>(to)});
        }
    }

private:
    int add(Steps &in, Step step)
    {
        if (++_count >= MOST_STEPS) {
            return -1;
        }
        in.all.push_back(step);
        return static_cast<int>(in.all.size()) - 1;
    }
    int &_count;
    std::map<const Node *, uint16_t> _ahead;
};

class Run {
public:
    Run(const std::vector<Code> &text, int64_t &work) : _text(text), _work(work) {}

    // Where in the text it can be: for each place whether what looks ahead begins there, or only whether it is anywhere
    bool found(const Steps &steps, std::vector<bool> *where)
    {
        std::vector<std::vector<bool>> ahead;
        for (const Steps &one : steps.ahead) {
            ahead.emplace_back(_text.size() + 1);
            found(one, &ahead.back());
        }
        const size_t last = _text.size();
        std::vector<uint16_t> now, next;
        std::vector<uint32_t> seen(steps.all.size(), 0);
        bool any = false;
        for (size_t n = 0; n <= last && _work >= 0; n++) {
            const size_t place = steps.back ? last - n : n;
            const uint32_t round = static_cast<uint32_t>(n) + 1;
            std::vector<uint16_t> open = std::move(next);
            open.push_back(static_cast<uint16_t>(steps.start));         // It may begin anywhere
            now.clear();
            bool done = false;
            while (!open.empty()) {
                const uint16_t at = open.back();
                open.pop_back();
                if (seen[at] == round) {
                    continue;
                }
                seen[at] = round;
                _work--;
                const Step &one = steps.all[at];
                switch (one.is) {
                case Step::Done: done = true; break;
                case Step::Letter: now.push_back(at); break;
                case Step::Both: open.push_back(one.other), open.push_back(one.to); break;
                case Step::Place:
                    if (is_at(one.place, place)) {
                        open.push_back(one.to);
                    }
                    break;
                case Step::Ahead:
                case Step::NotAhead:
                    if (ahead[one.other][place] == (one.is == Step::Ahead)) {
                        open.push_back(one.to);
                    }
                    break;
                }
            }
            any = any || done;
            if (where) {
                (*where)[place] = done;
            } else if (done) {
                return true;
            }
            next.clear();
            if (n < last) {
                const Code letter = _text[steps.back ? place - 1 : place];
                for (const uint16_t at : now) {
                    _work -= steps.all[at].parts;           // All that it has, whether the letter is among the first or not, and also if the same class was asked about this letter before
                    if (has(*steps.all[at].set, letter)) {
                        next.push_back(steps.all[at].to);
                    }
                }
            }
        }
        return any;
    }

private:
    bool is_at(Node::Is what, size_t place) const
    {
        if (what == Node::Start || what == Node::End) {
            return place == (what == Node::Start ? 0 : _text.size());
        }
        const bool before = place > 0 && has(WORD, _text[place - 1]), after = place < _text.size() && has(WORD, _text[place]);
        return (before != after) == (what == Node::Edge);
    }
    const std::vector<Code> &_text;
    int64_t &_work;
};

} // namespace

Match look_for(const std::string &pattern, const std::string &text, int64_t &work)
{
    int64_t left = std::min(work, MOST_WORK);
    Node tree;
    if (!Reader(pattern).read(tree)) {
        return Match::BadPattern;
    }
    int count = 0;
    Steps steps;
    steps.start = Layer(count).lay(steps, tree, 0);
    if (steps.start < 0) {
        return Match::BadPattern;
    }
    const std::vector<Code> letters = codes_of(text);
    const int64_t there = left;
    left -= count;
    const bool found = Run(letters, left).found(steps, nullptr);
    work -= there - std::max<int64_t>(left, 0);         // One that goes beyond takes all that there was for it, and no more
    return left < 0 ? Match::TooMuch : found ? Match::Found : Match::Not;
}

} // namespace arx::a2ui
