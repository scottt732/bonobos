#include "../cards.hpp"
#include "../sizes.hpp"

#include <algorithm>
#include <cmath>

namespace arx {

static std::string id_or(const std::string &id, const std::string &label, const char *name)
{
    return id.empty() && make_id(label).empty() ? name : id;
}

static std::string name_or(const std::string &label, const char *what)
{
    return label.empty() ? word(what) : label;
}

std::string card_name(const std::string &card)
{
    CardFace is;
    if (!decks::parse(card, is)) {
        return word("card_none");
    }
    return is.is_joker() ? word(is.is_red() ? "card_joker_red" : "card_joker") : word("card_name", {{"rank", word("rank_" + std::string(decks::id_of_rank(is.rank)))}, {"suit", word("suit_" + std::string(decks::id_of(is.suit)))}});
}

// Whoever passes a card on that lies face down takes its code away, so without one it is a card all the same. A code that nothing has is a place for one, and so is none on what lies face up
static bool is_card(const std::string &card, bool face_up)
{
    CardFace is;
    return decks::parse(card, is) || (card.empty() && !face_up);
}

std::string card_words(const std::string &card, bool face_up)
{
    return !is_card(card, face_up) ? word("card_none") : face_up ? word("card_up", {{"card", card_name(card)}}) : word("card_down");
}

static Extent card_extent(const Theme &t, int size)
{
    const int wide = size > 0 ? size : sizes::CARD.of(t);
    return {wide, wide * 7 / 5};
}

static float corner(const Theme &t, int wide)
{
    return t.metrics.tiny ? 1 : LV_MAX(2.0f, static_cast<float>(wide) * 0.075f);
}

// --- Drawing ------------------------------------------------------------------------------------------------------

namespace {

// Shapes around a middle, all turned by the same angle
class Turned {
public:
    Turned(Painter &p, float cx, float cy, float degrees) : _p(p), _cx(cx), _cy(cy), _sin(std::sin(degrees / 57.29578f)), _cos(std::cos(degrees / 57.29578f)), _degrees(degrees) {}
    float x(float dx, float dy) const { return _cx + dx * _cos - dy * _sin; }
    float y(float dx, float dy) const { return _cy + dx * _sin + dy * _cos; }
    float degrees() const { return _degrees; }

    void disc(float dx, float dy, float radius, uint32_t color) { _p.disc(to_whole(x(dx, dy)), to_whole(y(dx, dy)), LV_MAX(1, to_whole(radius)), color); }
    void triangle(float x0, float y0, float x1, float y1, float x2, float y2, uint32_t color)
    {
        _p.triangle(to_whole(x(x0, y0)), to_whole(y(x0, y0)), to_whole(x(x1, y1)), to_whole(y(x1, y1)), to_whole(x(x2, y2)), to_whole(y(x2, y2)), color);
    }
    // In one piece: two triangles would have a seam
    void bar(float left, float top, float right, float low, uint32_t color)
    {
        if (right <= left || low <= top) {
            return;
        }
        if (_degrees == 0) {
            const int l = to_whole(_cx + left), t = to_whole(_cy + top);
            _p.rect({l, t, LV_MAX(1, to_whole(_cx + right) - l), LV_MAX(1, to_whole(_cy + low) - t)}, 0, color);
            return;
        }
        const float middle = (top + low) / 2;
        _p.line(to_whole(x(left, middle)), to_whole(y(left, middle)), to_whole(x(right, middle)), to_whole(y(right, middle)), LV_MAX(1, to_whole(low - top)), color, false);
    }
    void rounded(float w, float h, float radius, uint32_t color)
    {
        if (_degrees == 0) {
            const int l = to_whole(_cx - w / 2), t = to_whole(_cy - h / 2);
            _p.rect({l, t, to_whole(w), to_whole(h)}, to_whole(radius), color);
            return;
        }
        radius = LV_MIN(radius, LV_MIN(w, h) / 2);
        bar(-w / 2 + radius, -h / 2, w / 2 - radius, h / 2, color), bar(-w / 2, -h / 2 + radius, w / 2, h / 2 - radius, color);
        for (const int side : {-1, 1}) {
            for (const int end : {-1, 1}) {
                disc(static_cast<float>(side) * (w / 2 - radius), static_cast<float>(end) * (h / 2 - radius), radius, color);
            }
        }
    }
    void outline(float left, float top, float right, float low, float thick, uint32_t color)
    {
        bar(left, top, right, top + thick, color), bar(left, low - thick, right, low, color), bar(left, top, left + thick, low, color), bar(right - thick, top, right, low, color);
    }

private:
    Painter &_p;
    float _cx, _cy, _sin, _cos, _degrees;
};

// In seven rows of seven, for the few pixels of a tiny screen: the red ones are hollow
constexpr uint8_t TINY[4][7] = {{0x08, 0x1C, 0x3E, 0x7F, 0x6B, 0x08, 0x1C}, {0x36, 0x49, 0x41, 0x41, 0x22, 0x14, 0x08}, {0x08, 0x14, 0x22, 0x41, 0x22, 0x14, 0x08}, {0x1C, 0x1C, 0x6B, 0x7F, 0x6B, 0x08, 0x1C}};

// Within a square of `s`. `f` is its flip: -1 upside down
void suit_shape(Turned &at, Suit suit, float dx, float dy, float s, float f, uint32_t color)
{
    const auto disc = [&](float x, float y, float r) { at.disc(dx + f * x * s, dy + f * y * s, r * s, color); };
    const auto triangle = [&](float x0, float y0, float x1, float y1, float x2, float y2) { at.triangle(dx + f * x0 * s, dy + f * y0 * s, dx + f * x1 * s, dy + f * y1 * s, dx + f * x2 * s, dy + f * y2 * s, color); };
    const auto bar = [&](float l, float t, float r, float b) { at.bar(dx + (f > 0 ? l : -r) * s, dy + (f > 0 ? t : -b) * s, dx + (f > 0 ? r : -l) * s, dy + (f > 0 ? b : -t) * s, color); };
    const auto heart = [&](float up, float by, float r) {               // `up`: -1 for a spade's, which stands on its head
        const float d = std::sqrt(0.23f * 0.23f + 0.7f * 0.7f), angle = std::atan(0.23f / 0.7f) + std::asin(r / d), far = std::sqrt(d * d - r * r), tip = 0.5f;
        const float side = far * std::sin(angle), level = tip - far * std::cos(angle);
        disc(-0.23f, up * -0.2f + by, r), disc(0.23f, up * -0.2f + by, r);
        triangle(-side, up * level + by, side, up * level + by, 0, up * tip + by);
        triangle(-side, up * level + by, side, up * level + by, 0, up * (level - 0.3f) + by);
        bar(-0.23f, LV_MIN(up * -0.2f, up * level) + by, 0.23f, LV_MAX(up * -0.2f, up * level) + by + 0.02f);
    };
    switch (suit) {
    case Suit::Hearts: heart(1, 0, 0.255f); break;
    case Suit::Diamonds:
        triangle(0, -0.52f, 0.4f, 0, -0.4f, 0), triangle(0, 0.52f, 0.4f, 0, -0.4f, 0);
        bar(-0.38f, -0.03f, 0.38f, 0.03f);
        break;
    case Suit::Spades:
        heart(-1, 0, 0.24f);
        triangle(0, 0.05f, 0.2f, 0.5f, -0.2f, 0.5f);
        break;
    case Suit::Clubs:
        disc(0, -0.26f, 0.24f), disc(-0.25f, 0.1f, 0.24f), disc(0.25f, 0.1f, 0.24f);
        bar(-0.12f, -0.2f, 0.12f, 0.2f);
        triangle(0, 0, 0.2f, 0.5f, -0.2f, 0.5f);
        break;
    }
}

// Five points, for the corners of a joker
void star(Turned &at, float dx, float dy, float r, float f, uint32_t color)
{
    for (int i = 0; i < 5; i++) {
        const float angle = static_cast<float>(i) * 1.2566371f, beside = 0.62f;
        const auto x = [&](float turn, float far) { return dx + f * std::sin(angle + turn) * far; };
        const auto y = [&](float turn, float far) { return dy - f * std::cos(angle + turn) * far; };
        at.triangle(x(0, r), y(0, r), x(beside, 0.42f * r), y(beside, 0.42f * r), x(-beside, 0.42f * r), y(-beside, 0.42f * r), color);
    }
    at.disc(dx, dy, 0.42f * r, color);
}

} // namespace

void paint_suit(Painter &p, Suit suit, float cx, float cy, float size, uint32_t color, float turned)
{
    if (p.theme.metrics.tiny || size < 9) {
        const bool flip = turned > 90 && turned < 270;
        for (int row = 0; row < 7; row++) {
            for (int column = 0; column < 7; column++) {
                if (TINY[static_cast<int>(suit)][flip ? 6 - row : row] >> (6 - column) & 1) {
                    p.rect({to_whole(cx) - 3 + column, to_whole(cy) - 3 + row, 1, 1}, 0, color);
                }
            }
        }
        return;
    }
    Turned at(p, cx, cy, turned);
    suit_shape(at, suit, 0, 0, size, 1, color);
}

// Half of a figure, from the middle of the card up: a head with what it wears. The other half is the same, turned around
static void half_figure(Turned &at, int rank, float w, float h, float f, uint32_t ink, uint32_t pale)
{
    const auto y = [&](float share) { return -f * share * h; };         // Up from the middle
    const auto x = [&](float share) { return f * share * w; };
    const auto bar = [&](float l, float low, float r, float top, uint32_t color) { at.bar(LV_MIN(x(l), x(r)), LV_MIN(y(low), y(top)), LV_MAX(x(l), x(r)), LV_MAX(y(low), y(top)), color); };
    at.triangle(x(-0.21f), y(0), x(0.21f), y(0), x(0), y(0.17f), ink);                          // Shoulders
    bar(-0.21f, 0, 0.21f, 0.025f, ink);
    at.disc(x(0), y(0.145f), 0.09f * w, ink), at.disc(x(0), y(0.145f), 0.068f * w, pale);       // A face
    if (rank == KING) {                                 // Three points, and a beard
        bar(-0.115f, 0.195f, 0.115f, 0.225f, ink);
        for (const float point : {-0.08f, 0.0f, 0.08f}) {
            at.triangle(x(point - 0.042f), y(0.222f), x(point + 0.042f), y(0.222f), x(point * 1.3f), y(point == 0 ? 0.295f : 0.275f), ink);
        }
        at.triangle(x(-0.06f), y(0.125f), x(0.06f), y(0.125f), x(0), y(0.075f), ink);
    } else if (rank == QUEEN) {                         // A row of pearls, and hair at both sides
        bar(-0.1f, 0.195f, 0.1f, 0.215f, ink);
        for (const float pearl : {-0.09f, -0.045f, 0.0f, 0.045f, 0.09f}) {
            at.disc(x(pearl), y(0.24f - std::fabs(pearl) * 0.12f), 0.024f * w, ink);
        }
        for (const float side : {-0.1f, 0.1f}) {
            at.disc(x(side), y(0.12f), 0.034f * w, ink), at.disc(x(side * 1.05f), y(0.085f), 0.03f * w, ink);
        }
    } else {                                            // A flat cap with a feather
        bar(-0.115f, 0.19f, 0.115f, 0.225f, ink);
        at.triangle(x(0.03f), y(0.215f), x(0.09f), y(0.215f), x(0.17f), y(0.29f), ink);
        at.disc(x(-0.09f), y(0.207f), 0.03f * w, ink);
    }
}

void paint_card(Painter &p, float cx, float cy, Extent size, float turned, const std::string &card, bool face_up, uint32_t behind, uint32_t edge, int edge_width)
{
    const Theme &t = p.theme;
    const bool tiny = t.metrics.tiny, bit = t.skin.one_bit();
    const CardColors look = card_colors(t, behind);
    const float w = static_cast<float>(size.w), h = static_cast<float>(size.h), radius = corner(t, size.w), line = tiny ? 1 : LV_MAX(1.0f, static_cast<float>(t.px(2)));
    const int reach = edge_width + 2 + to_whole(turned == 0 ? h / 2 : std::sqrt(w * w + h * h) / 2);       // However it is turned
    if (!p.shows({to_whole(cx) - reach, to_whole(cy) - reach, 2 * reach + 1, 2 * reach + 1})) {
        return;
    }
    Turned at(p, cx, cy, turned);
    CardFace is;
    if (edge_width) {
        at.rounded(w + 2 * static_cast<float>(edge_width), h + 2 * static_cast<float>(edge_width), radius + static_cast<float>(edge_width), edge);
        if (bit) {                                      // Or white would run into white
            at.rounded(w + 2 * static_cast<float>(edge_width) - 2, h + 2 * static_cast<float>(edge_width) - 2, radius + static_cast<float>(edge_width) - 1, 0);
        }
    }
    decks::parse(card, is);
    if (!is_card(card, face_up)) {                      // A place for one
        at.rounded(w, h, radius, look.place), at.rounded(w - 2 * line, h - 2 * line, radius - line, behind);
        return;
    }
    at.rounded(w, h, radius, look.line);
    at.rounded(w - 2 * line, h - 2 * line, LV_MAX(0.0f, radius - line), look.face);
    if (!face_up) {                                     // The back: a field in the skin's colour, with a lattice, the same whichever way it lies
        const float in = tiny ? 2 : 0.07f * w, bw = w - 2 * in, bh = h - 2 * in;
        at.bar(-bw / 2, -bh / 2, bw / 2, bh / 2, look.back);
        const int across = tiny ? 2 : 4, down = tiny ? 3 : 6;
        for (int row = 0; row < down; row++) {
            for (int column = 0; column < across; column++) {
                const float x = (static_cast<float>(column) + 0.5f) / static_cast<float>(across) * bw - bw / 2, y = (static_cast<float>(row) + 0.5f) / static_cast<float>(down) * bh - bh / 2;
                if (tiny) {
                    at.bar(x - 1, y - 1, x + 1, y + 1, look.back_mark);
                    continue;
                }
                const float dx = bw / static_cast<float>(across) * 0.34f, dy = bh / static_cast<float>(down) * 0.34f;
                at.triangle(x, y - dy, x + dx, y, x - dx, y, look.back_mark), at.triangle(x, y + dy, x + dx, y, x - dx, y, look.back_mark);
            }
        }
        return;
    }
    const uint32_t ink = is.is_red() ? look.red : look.black;
    const std::string letter = is.is_joker() ? std::string() : is.rank >= 2 && is.rank <= 10 ? std::to_string(is.rank) : word("rank_short_" + std::string(decks::id_of_rank(is.rank)));
    if (tiny) {                                         // A letter and a sign are all that fits
        const int left = to_whole(cx - w / 2), top = to_whole(cy - h / 2);
        if (is.is_joker()) {
            p.icon(icons::star, to_whole(cx), to_whole(cy), 11, ink);
        } else {
            p.text(t.fonts.small, letter, {left + 2, top + 2, size.w - 3, t.fonts.small.cap}, Align::Left, ink);
            paint_suit(p, is.suit, cx + (letter.size() > 1 ? 0 : 2), cy + h / 2 - 7, 7, ink);
        }
        return;
    }
    // The corners, each the right way up for who sits there
    const Face &face = size.w >= t.px(150) ? t.fonts.text : t.fonts.small;
    for (const float f : {1.0f, -1.0f}) {
        const float x = f * (card_places::INDEX_X - 0.5f) * w, y = f * (card_places::INDEX_Y - 0.5f) * h, below = f * (card_places::INDEX_SUIT - 0.5f) * h;
        if (is.is_joker()) {
            star(at, x, y, 0.1f * w, f, ink);
            continue;
        }
        p.turned_text(face, letter, at.x(x, y), at.y(x, y), turned + (f < 0 ? 180 : 0), ink);
        suit_shape(at, is.suit, x, below, 0.145f * w, f, ink);
    }
    if (is.is_joker()) {                                // A cap with three points and bells
        const float s = 0.62f * w;
        for (const float side : {-1.0f, 1.0f}) {
            at.triangle(side * 0.42f * s, 0.18f * s, 0, 0.18f * s, side * 0.52f * s, -0.22f * s, ink);
            at.disc(side * 0.52f * s, -0.24f * s, 0.075f * s, ink);
        }
        at.triangle(-0.24f * s, 0.18f * s, 0.24f * s, 0.18f * s, 0, -0.44f * s, mix(ink, look.face, 45));
        at.disc(0, -0.46f * s, 0.075f * s, ink);
        at.bar(-0.42f * s, 0.18f * s, 0.42f * s, 0.32f * s, ink);
        return;
    }
    if (is.rank > 10) {
        const float left = (card_places::LEFT - 0.5f - 0.1f) * w, top = (0.09f - 0.5f) * h;
        at.outline(left, top, -left, -top, line, ink);
        for (const float f : {1.0f, -1.0f}) {
            suit_shape(at, is.suit, f * (left + 0.1f * w), f * (top + 0.075f * h), 0.14f * w, f, ink);
            half_figure(at, is.rank, w, h, f, ink, look.face);
        }
        at.bar(left, -line / 2, -left, line / 2, look.face);
        return;
    }
    const float side = is.rank == ACE ? 0.42f * w : 0.185f * w;
    for (const decks::Pip &one : decks::pips(is.rank)) {
        const float x = (card_places::LEFT + one.x * (card_places::RIGHT - card_places::LEFT) - 0.5f) * w, y = (card_places::TOP + one.y * (card_places::LOW - card_places::TOP) - 0.5f) * h;
        suit_shape(at, is.suit, x, y, side, one.turned ? -1.0f : 1.0f, ink);
    }
}

// --- PlayingCard --------------------------------------------------------------------------------------------------

PlayingCard::PlayingCard(lv_obj_t *parent, PlayingCardOptions options) : Component(parent, id_or(options.id, options.label, "card"), options.label), _options(std::move(options))
{
    set_touchable(static_cast<bool>(_options.on_press));
}

void PlayingCard::set_card(std::string card, bool face_up)
{
    _options.card = std::move(card), _options.face_up = face_up;
    invalidate();
    changed();
}

void PlayingCard::activate(int)
{
    invalidate();
    call(_options.on_press);
}

std::string PlayingCard::reads() const
{
    const std::string is = card_words(_options.card, _options.face_up);
    return label().empty() ? is : word("label_and_value", {{"label", label()}, {"value", is}});
}

void PlayingCard::describe(std::vector<Affordance> &to) const
{
    if (_options.on_press) {
        Affordance one = about(Kind::Action);
        one.label = reads();
        to.push_back(std::move(one));
    }
}

Result PlayingCard::perform(const std::string &, const Operation &operation)
{
    const Result can = press_only(operation);
    if (can == Result::Done) {
        activate(0);
    }
    return can;
}

Extent PlayingCard::measure(int)
{
    return card_extent(theme(), _options.size);
}

int PlayingCard::stop_radius(int) const
{
    return to_whole(corner(theme(), bounds().w));
}

void PlayingCard::paint(Painter &p)
{
    const Box box = bounds();
    paint_card(p, static_cast<float>(box.w) / 2, static_cast<float>(box.h) / 2, {box.w, box.h}, 0, _options.card, _options.face_up, behind());
}

Ref<PlayingCard> playing_card(lv_obj_t *parent, PlayingCardOptions options)
{
    return make_with<PlayingCard>(parent, std::move(options));
}

// --- CardHand -----------------------------------------------------------------------------------------------------

// One without an id is the same as before if that card was there without one, so that the others keep theirs when it is played. It never goes by its place. Those that lie face down, or did, keep theirs only as long as they lie in
// the order that they had: after a shuffle an id that went along would say where each of them is
void CardHand::name_them(std::vector<HandCard> &cards)
{
    std::vector<std::string> taken, named;
    for (const HandCard &one : cards) {
        taken.push_back(one.id);
    }
    const auto is_in = [](const std::vector<std::string> &ids, const std::string &id) { return std::find(ids.begin(), ids.end(), id) != ids.end(); };
    std::vector<const HandCard *> was(cards.size(), nullptr);
    const HandCard *last = nullptr;
    bool shuffled = false;
    const auto hidden = [&](size_t i) { return was[i] && !(cards[i].face_up && was[i]->face_up); };
    for (size_t i = 0; i < cards.size(); i++) {
        for (const HandCard &before : _options.cards) {
            if (cards[i].id.empty() && !was[i] && before.card == cards[i].card && is_in(_named, before.id) && !is_in(taken, before.id)) {
                was[i] = &before;
                taken.push_back(before.id);
            }
        }
        if (hidden(i)) {
            shuffled = shuffled || (last && was[i] < last);
            last = was[i];
        }
    }
    for (size_t i = 0; i < cards.size(); i++) {
        HandCard &one = cards[i];
        const bool own = one.id.empty();
        if (was[i] && !(shuffled && hidden(i))) {
            one.id = was[i]->id;
        }
        while (one.id.empty()) {
            const std::string id = "card-" + std::to_string(++_count);
            if (!is_in(taken, id)) {
                one.id = id;
                taken.push_back(id);
            }
        }
        if (own) {
            named.push_back(one.id);
        }
    }
    _named = std::move(named);
    std::vector<std::string> ids, none;                 // Two that the app called the same are two
    for (const HandCard &one : cards) {
        ids.push_back(one.id), none.push_back({});
    }
    give_ids(ids, none);
    for (size_t i = 0; i < cards.size(); i++) {
        cards[i].id = ids[i];
    }
}

CardHand::CardHand(lv_obj_t *parent, CardHandOptions options) : Component(parent, id_or(options.id, options.label, "hand"), options.label), _options(std::move(options))
{
    std::vector<HandCard> cards = std::exchange(_options.cards, {});
    name_them(cards);
    _options.cards = std::move(cards);
    std::vector<std::string> picked = std::move(_options.picked);
    _options.picked.clear();
    pick(std::move(picked));
    set_width(_options.width);
    set_touchable(true);
    let_through(_options.lets_through);
}

int CardHand::find(const std::string &id) const
{
    for (int i = 0; i < stops(); i++) {
        if (_options.cards[static_cast<size_t>(i)].id == id) {
            return i;
        }
    }
    return -1;
}

bool CardHand::is_picked(const std::string &id) const
{
    return std::find(_options.picked.begin(), _options.picked.end(), id) != _options.picked.end();
}

void CardHand::set_cards(std::vector<HandCard> cards)
{
    const std::vector<HandCard> before = _options.cards;
    name_them(cards);
    _options.cards = std::move(cards);
    pick(std::vector<std::string>(_options.picked));
    invalidate();
    changed();
    stage()->rearranged(*this, [&](int stop) { return same_in(_options.cards, before, stop); });
}

void CardHand::pick(std::vector<std::string> ids)
{
    std::vector<std::string> there;                     // From left to right
    for (const HandCard &one : _options.cards) {
        if (std::find(ids.begin(), ids.end(), one.id) != ids.end() && (_options.most <= 0 || static_cast<int>(there.size()) < _options.most)) {
            there.push_back(one.id);
        }
    }
    _options.picked = std::move(there);
    invalidate();
    changed();
}

bool CardHand::set_picked(const std::string &id, bool picked)
{
    if (is_picked(id) == picked) {
        return false;
    }
    std::vector<std::string> ids = _options.picked;
    if (picked && _options.most == 1) {
        ids.clear();                                    // One goes for the other
    }
    if (picked && _options.most > 0 && static_cast<int>(ids.size()) >= _options.most) {
        _refused = because("too_many");
        invalidate();
        return false;
    }
    picked ? void(ids.push_back(id)) : void(ids.erase(std::find(ids.begin(), ids.end(), id)));
    _refused = {};
    pick(std::move(ids));
    const std::vector<std::string> now = _options.picked;
    call(_options.on_pick, now);
    return true;
}

void CardHand::activate(int stop)
{
    if (stop < 0 || stop >= stops()) {
        return;
    }
    const std::string id = _options.cards[static_cast<size_t>(stop)].id;
    if (_options.picks) {
        set_picked(id, !is_picked(id));
    } else {
        call(_options.on_play, id);
    }
}

void CardHand::describe(std::vector<Affordance> &to) const
{
    Affordance one = about(Kind::List);
    one.label = name_or(label(), "hand");
    for (const HandCard &card : _options.cards) {
        one.items.push_back({card.id, card_words(card.card, card.face_up), is_picked(card.id)});
    }
    one.total = stops();
    one.focused = stage()->focused() == this ? stage()->focused_stop() : -1;
    to.push_back(std::move(one));
    if (_options.picks) {
        Affordance back = about(Kind::Action);
        back.id += "-put-back";
        back.label = word("label_and_part", {{"label", name_or(label(), "hand")}, {"part", word("part_put_back")}});
        back.enabled = back.enabled && !_options.picked.empty();
        to.push_back(std::move(back));
    }
}

Result CardHand::perform(const std::string &which, const Operation &operation)
{
    if (which != id()) {
        if (operation.op != Op::Invoke) {
            return Result::Unsupported;
        }
        return operation.option.empty() ? Result::BadArguments : find(operation.option) < 0 ? Result::UnknownOption : set_picked(operation.option, false) ? Result::Done : Result::NoEffect;
    }
    const int now = stage()->focused() == this ? stage()->focused_stop() : -1;
    if (operation.op == Op::Move || operation.op == Op::Focus) {
        const int to = stops() ? moved_by(now, operation, stops()) : -1;
        if (to < 0) {
            return operation.op == Op::Focus ? Result::BadArguments : Result::NoEffect;
        }
        if (operation.op == Op::Move && to == now) {
            return Result::NoEffect;
        }
        stage()->turn_to(this, to);
        return Result::Done;
    }
    if (operation.op != Op::Select) {
        return Result::Unsupported;
    }
    if (!stops()) {
        return Result::NoEffect;
    }
    const int at = operation.option.empty() ? now : find(operation.option);
    if (at < 0) {
        return Result::UnknownOption;
    }
    const std::string id = _options.cards[static_cast<size_t>(at)].id;
    if (!_options.picks) {
        activate(at);
        return Result::Done;
    }
    return is_picked(id) || set_picked(id, true) ? Result::Done : Result::NoEffect;     // Picking it twice is picking it
}

std::string CardHand::reads() const
{
    std::vector<std::string> all;
    int down = 0;
    for (const HandCard &one : _options.cards) {
        if (!one.face_up) {
            down++;
            continue;
        }
        all.push_back(joined({card_name(one.card), is_picked(one.id) ? word("card_picked") : std::string()}));
    }
    if (down) {
        all.push_back(word("cards_down", {{"n", std::to_string(down)}}));
    }
    return word("label_and_value", {{"label", name_or(label(), "hand")}, {"value", all.empty() ? word("cards", {{"n", "0"}}) : sentences(all)}});
}

Extent CardHand::card_size() const
{
    return card_extent(theme(), _options.size);
}

static constexpr float FAN = 44, FAN_EACH = 9;          // Degrees, of all of it at most, and from one to the next
static constexpr float FAR = 2.1f;                      // From the middle of a card to the point around which they are turned, in heights of a card

int CardHand::raised() const
{
    return focused_stop();
}

CardHand::Lies CardHand::lies(int index) const
{
    const Theme &t = theme();
    const Extent card = card_size();
    const int count = LV_MAX(1, stops()), top = title_height(t, !label().empty());
    const float w = static_cast<float>(card.w), h = static_cast<float>(card.h), wide = static_cast<float>(bounds().w), at = static_cast<float>(index) - static_cast<float>(count - 1) / 2;
    const float room = t.metrics.tiny ? 6 : static_cast<float>(t.px(26)), up = (is_picked(_options.cards[static_cast<size_t>(index)].id) ? 0.5f * room : 0) + (raised() == index ? 0.5f * room : 0);
    Lies one = {wide / 2, static_cast<float>(top) + room + h / 2, 0};
    if (!_options.fan || t.metrics.tiny) {              // Beside each other, or over each other as far as that takes
        const float gap = t.metrics.tiny ? 2 : static_cast<float>(t.px(8)), each = count < 2 ? 0 : LV_MIN(w + gap, (wide - w) / static_cast<float>(count - 1));
        one.x += at * each, one.y -= up;
        return one;
    }
    const float far = FAR * h, most = std::asin(LV_CLAMP(0.0f, (wide - w * 1.25f) / 2 / far, 1.0f)) * 57.29578f * 2;      // So that the outer ones are whole
    const float each = count < 2 ? 0 : LV_MIN(FAN_EACH, LV_MIN(FAN, most) / static_cast<float>(count - 1));
    one.turned = at * each;
    const float turned = one.turned / 57.29578f;
    one.x += std::sin(turned) * (far + up), one.y += far - std::cos(turned) * (far + up);
    return one;
}

int CardHand::under(int x, int y) const
{
    const Extent card = card_size();
    for (int i = stops(); i-- > 0;) {                   // Each lies over the one before
        const Lies one = lies(i);
        const float turned = one.turned / 57.29578f, dx = static_cast<float>(x) - one.x, dy = static_cast<float>(y) - one.y;
        const float across = dx * std::cos(turned) + dy * std::sin(turned), down = dy * std::cos(turned) - dx * std::sin(turned);
        if (std::fabs(across) <= static_cast<float>(card.w) / 2 && std::fabs(down) <= static_cast<float>(card.h) / 2) {
            return i;
        }
    }
    return -1;
}

// What can be seen of it: from its left edge to that of the next one
Box CardHand::stop_box(int stop) const
{
    if (stop < 0 || stop >= stops()) {
        return {0, 0, 1, 1};
    }
    const Extent card = card_size();
    const Lies one = lies(stop);
    int wide = card.w;
    if (stop + 1 < stops()) {
        wide = LV_CLAMP(1, to_whole(lies(stop + 1).x - one.x), card.w);
    }
    return {to_whole(one.x) - card.w / 2, to_whole(one.y) - card.h / 2, wide, card.h};
}

Extent CardHand::measure(int width)
{
    const Theme &t = theme();
    const Extent card = card_size();
    const bool fan = _options.fan && !t.metrics.tiny;
    width = width == NATURAL ? t.metrics.column() : width;
    // The outer ones hang lower, and their corners lower still
    const float turned = fan ? FAN / 2 / 57.29578f : 0, h = static_cast<float>(card.h);
    const int lower = to_whole(FAR * h * (1 - std::cos(turned)) + static_cast<float>(card.w) / 2 * std::sin(turned));
    return {width, title_height(t, !label().empty()) + (t.metrics.tiny ? 6 : t.px(26)) + card.h + lower + (t.metrics.tiny ? 1 : t.px(6))};
}

void CardHand::paint(Painter &p)
{
    const Theme &t = theme();
    const bool tiny = t.metrics.tiny;
    if (!label().empty()) {
        const int at = focused_stop();
        const std::string says = _refused ? _refused.words : at >= 0 && at < stops() ? card_words(_options.cards[static_cast<size_t>(at)].card, _options.cards[static_cast<size_t>(at)].face_up) : word("cards", {{"n", std::to_string(stops())}});
        paint_title(p, label(), at >= 0 && at < stops() && !_refused && _options.cards[static_cast<size_t>(at)].face_up ? card_name(_options.cards[static_cast<size_t>(at)].card) : says, bounds().w, behind());
    }
    const uint32_t focus = t.skin.one_bit() ? 0xFFFFFF : t.colors().focus, chosen = t.skin.one_bit() ? 0xFFFFFF : readable(t.colors().primary.color, behind(), 3);
    const int edge = tiny ? 2 : t.px(5);
    for (int i = 0; i < stops(); i++) {
        const HandCard &one = _options.cards[static_cast<size_t>(i)];
        const Lies at = lies(i);
        const bool here = i == raised(), picked = is_picked(one.id);
        paint_card(p, at.x, at.y, card_size(), at.turned, one.card, one.face_up, behind(), here ? focus : chosen, here ? edge : picked ? (tiny ? 1 : t.px(4)) : 0);
    }
    if (!stops()) {
        const Lies at = {static_cast<float>(bounds().w) / 2, static_cast<float>(title_height(t, !label().empty()) + (tiny ? 6 : t.px(26))) + static_cast<float>(card_size().h) / 2, 0};
        paint_card(p, at.x, at.y, card_size(), 0, {}, true, behind());
    }
}

void CardHand::tapped(int x, int y)
{
    if (!enabled()) {
        return;
    }
    const int on = under(x, y);
    if (on < 0) {
        stage()->tapped_beside();
        return;
    }
    if (take_dial(on)) {
        activate(on);
    }
}

Ref<CardHand> card_hand(lv_obj_t *parent, CardHandOptions options)
{
    return make_with<CardHand>(parent, std::move(options));
}

// --- CardPile -----------------------------------------------------------------------------------------------------

CardPile::CardPile(lv_obj_t *parent, CardPileOptions options) : Component(parent, id_or(options.id, options.label, "pile"), options.label), _options(std::move(options))
{
    _options.count = LV_MAX(0, _options.count);
    set_touchable(static_cast<bool>(_options.on_press));
}

void CardPile::set(int count, std::string top, bool face_up)
{
    _options.count = LV_MAX(0, count), _options.top = std::move(top), _options.face_up = face_up;
    invalidate();
    changed();
}

void CardPile::activate(int)
{
    invalidate();
    call(_options.on_press);
}

std::string CardPile::says() const
{
    const std::string count = _options.count ? word("cards", {{"n", std::to_string(_options.count)}}) : word("pile_empty");
    CardFace is;
    return joined({count, !_options.count ? std::string() : _options.face_up && decks::parse(_options.top, is) ? word("card_on_top", {{"card", card_name(_options.top)}}) : word("pile_down")});
}

std::string CardPile::reads() const
{
    return word("label_and_value", {{"label", name_or(label(), "pile")}, {"value", says()}});
}

void CardPile::describe(std::vector<Affordance> &to) const
{
    if (_options.on_press) {
        Affordance one = about(Kind::Action);
        one.label = reads();
        to.push_back(std::move(one));
    }
}

Result CardPile::perform(const std::string &, const Operation &operation)
{
    const Result can = press_only(operation);
    if (can == Result::Done) {
        activate(0);
    }
    return can;
}

// More of them stand higher, up to a few edges
int CardPile::deep() const
{
    const int each = theme().metrics.tiny ? 1 : theme().px(3);
    return each * (_options.count > 20 ? 3 : _options.count > 5 ? 2 : _options.count > 1 ? 1 : 0);
}

Box CardPile::stop_box(int) const
{
    const Theme &t = theme();
    const Extent card = card_extent(t, _options.size);
    const int all = t.metrics.tiny ? 3 : t.px(9);
    return {(bounds().w - card.w - all) / 2, all - deep(), card.w + deep(), card.h + deep()};
}

int CardPile::stop_radius(int) const
{
    return to_whole(corner(theme(), card_extent(theme(), _options.size).w));
}

Extent CardPile::measure(int)
{
    const Theme &t = theme();
    const Extent card = card_extent(t, _options.size);
    const int all = t.metrics.tiny ? 3 : t.px(9), below = label().empty() && !_options.shows_count ? 0 : t.fonts.small.cap + (t.metrics.tiny ? 2 : t.px(14));
    return {card.w + all, card.h + all + below};
}

void CardPile::paint(Painter &p)
{
    const Theme &t = theme();
    const Extent card = card_extent(t, _options.size);
    const int all = t.metrics.tiny ? 3 : t.px(9), each = t.metrics.tiny ? 1 : t.px(3), left = (bounds().w - card.w - all) / 2;
    const float x = static_cast<float>(left) + static_cast<float>(card.w) / 2, y = static_cast<float>(all) + static_cast<float>(card.h) / 2;
    CardFace is;
    const bool known = decks::parse(_options.top, is), up = _options.face_up && known;
    for (int by = _options.count ? deep() : 0; by > 0; by -= each) {    // Those below look out at the top right
        paint_card(p, x + static_cast<float>(by), y - static_cast<float>(by), card, 0, "AS", false, behind());
    }
    paint_card(p, x, y, card, 0, !_options.count ? std::string() : known ? _options.top : "AS", up || !_options.count, behind());        // An empty one is a place, and no card that nobody knows
    const std::string count = _options.shows_count ? std::to_string(_options.count) : std::string();
    const std::string words = label().empty() || t.metrics.tiny ? (count.empty() ? label() : count) : count.empty() ? label() : word("name_and_value", {{"name", label()}, {"value", count}});
    if (!words.empty()) {
        p.text(t.fonts.small, words, {0, bounds().h - t.fonts.small.cap - 1, bounds().w, t.fonts.small.cap}, Align::Center, readable(t.colors().muted, behind()));
    }
}

Ref<CardPile> card_pile(lv_obj_t *parent, CardPileOptions options)
{
    return make_with<CardPile>(parent, std::move(options));
}

} // namespace arx
