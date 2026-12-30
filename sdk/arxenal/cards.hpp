#pragma once

#include "decks.hpp"
#include "parts.hpp"

// Playing cards, drawn from shapes. decks.hpp has their order and a shuffle. A card is named by a short text that is the same in every language: "QH", "10S", "JOKER", as decks::code() gives it. Which one it is nobody hears while it
// lies face down, also not by its id: so the ids that the kit makes say nothing about it, and an app that gives its own does well to do the same
namespace arx {

std::string card_name(const std::string &card);         // "Queen of hearts", in the app's words
std::string card_words(const std::string &card, bool face_up);      // "Queen of hearts, face up", "a card, face down", or "no card"

struct PlayingCardOptions {
    std::string card{};                         // "QH". Empty, or nothing that there is: a place for one
    std::string label{};                        // Before its name, to others: "Trump"
    std::string id{};                           // "card" without a label
    bool face_up = true;
    int size = 0;                               // How wide. 0: 110 pixels on a 466 pixel screen. It is 7 to 5 high
    std::function<void()> on_press{};           // Then it can be pressed, and others can as well
    bool disabled = false, hidden = false, learning = false;
    std::string why_disabled{};
};

// One card. Its suit is told by its shape, and never by a colour alone
class PlayingCard final : public Component {
public:
    PlayingCard(lv_obj_t *parent, PlayingCardOptions options);
    void set_card(std::string card, bool face_up);
    const std::string &card() const { return _options.card; }
    bool face_up() const { return _options.face_up; }
    int stops() const override { return _options.on_press ? 1 : 0; }
    void activate(int stop) override;
    void describe(std::vector<Affordance> &to) const override;
    std::string reads() const override;         // "Queen of hearts, face up"

protected:
    Extent measure(int width) override;
    void paint(Painter &p) override;
    int stop_radius(int stop) const override;
    Result perform(const std::string &id, const Operation &operation) override;

private:
    PlayingCardOptions _options;
};
Ref<PlayingCard> playing_card(lv_obj_t *parent, PlayingCardOptions options);

struct HandCard {
    std::string id{};                           // Left out: card-1 and so on, which says nothing about it. It keeps that while the same card is in the hand, but for those that lie face down once their order is another: they all get new ones
    std::string card{};                         // "QH"
    bool face_up = true;
};

struct CardHandOptions {
    std::string label{};
    std::string id{};                           // "hand" without a label
    std::vector<HandCard> cards{};              // From left to right
    bool fan = true;                            // Off: a row
    bool picks = false;                         // A press picks a card, or puts it back, and nothing is played
    std::vector<std::string> picked{};          // Ids of those that are picked: they stand out
    int most = 0;                               // So many can be picked at once. 0: as many as there are
    int size = 0;                               // How wide a card is. 0: 110 pixels on a 466 pixel screen
    int width = FILL;
    bool lets_through = false;  // A finger that comes down beside the cards isn't for it, but for what is behind: for who puts it into a scene of its own. The dial and others don't notice
    std::function<void(const std::string &id)> on_play{};       // It is to be played. What becomes of it the app says, by other cards
    std::function<void(const std::vector<std::string> &ids)> on_pick{};         // All that are picked now, from left to right
    bool disabled = false, hidden = false, learning = false;
    std::string why_disabled{};
};

// The cards that somebody holds. The dial goes from one to the next, which is raised, and a press plays it or picks it. A card is known by its id and never by its place, so the dial stays on it when others come or go. To
// others it is a list, <id>: selecting one plays it, or picks it, and with `picks` <id>-put-back puts one back
class CardHand final : public Component {
public:
    CardHand(lv_obj_t *parent, CardHandOptions options);
    static constexpr int MOST = 20;             // `most` in the catalogue's shown_as.json: a list with more isn't for it
    const std::vector<HandCard> &cards() const { return _options.cards; }
    void set_cards(std::vector<HandCard> cards);        // Those that are gone aren't picked any more. Doesn't call back
    const std::vector<std::string> &picked() const { return _options.picked; }
    void pick(std::vector<std::string> ids);            // Doesn't call back
    int stops() const override { return static_cast<int>(_options.cards.size()); }
    Box stop_box(int stop) const override;
    void activate(int stop) override;
    bool marks_focus() const override { return true; }
    Reason refused() const override { return _refused; }
    void left() override { _refused = {}; }
    void stop_reached(int) override { _refused = {}; }
    bool together() const override { return _options.picks; }
    void describe(std::vector<Affordance> &to) const override;
    std::string reads() const override;
    const char *id_endings() const override { return _options.picks ? "-put-back" : ""; }

    struct Lies {                               // The middle of a card, and how far it is turned, in degrees clockwise
        float x, y, turned;
    };
    Lies lies(int index) const;                 // As it is drawn now
    int under(int x, int y) const;              // The one on top there, or -1

protected:
    Extent measure(int width) override;
    void paint(Painter &p) override;
    void tapped(int x, int y) override;
    bool is_drawn(int x, int y) const override { return under(x, y) >= 0; }
    Result perform(const std::string &id, const Operation &operation) override;

private:
    int find(const std::string &id) const;
    bool is_picked(const std::string &id) const;
    bool set_picked(const std::string &id, bool picked);        // From a person. False if it is so already, or no more fit
    int raised() const;
    Extent card_size() const;
    void name_them(std::vector<HandCard> &cards);
    CardHandOptions _options;
    std::vector<std::string> _named;            // Ids that the kit gave
    int _count = 0;
    Reason _refused{};
};
Ref<CardHand> card_hand(lv_obj_t *parent, CardHandOptions options);

struct CardPileOptions {
    std::string label{};                        // Below it, with how many there are
    std::string id{};                           // "pile" without a label
    int count = 0;
    std::string top{};                          // The one on top, such as "QH". Nobody hears of it while it is face down
    bool face_up = false;
    bool shows_count = true;
    int size = 0;                               // How wide a card is. 0: 110 pixels on a 466 pixel screen
    std::function<void()> on_press{};           // Such as to draw one, or to lay one here. Also of an empty one
    bool disabled = false, hidden = false, learning = false;
    std::string why_disabled{};
};

// Cards on top of each other: the one on top, and how many there are. An empty one is a place
class CardPile final : public Component {
public:
    CardPile(lv_obj_t *parent, CardPileOptions options);
    void set(int count, std::string top, bool face_up);
    int count() const { return _options.count; }
    int stops() const override { return _options.on_press ? 1 : 0; }
    Box stop_box(int stop) const override;
    void activate(int stop) override;
    void describe(std::vector<Affordance> &to) const override;
    std::string reads() const override;         // "Stock: 23 cards, face down"

protected:
    Extent measure(int width) override;
    void paint(Painter &p) override;
    int stop_radius(int stop) const override;
    Result perform(const std::string &id, const Operation &operation) override;

private:
    std::string says() const;
    int deep() const;                           // How far the cards below stand out
    CardPileOptions _options;
};
Ref<CardPile> card_pile(lv_obj_t *parent, CardPileOptions options);

// Where things lie on a card, in shares of its width and its height, for the pictures and the cases
namespace card_places {
constexpr float LEFT = 0.34f, RIGHT = 0.66f, TOP = 0.17f, LOW = 0.83f;          // The middles of the outermost signs
constexpr float INDEX_X = 0.13f, INDEX_Y = 0.12f, INDEX_SUIT = 0.24f;           // The middle of the letter at its corner, and of the sign below. The same again at the other corner, upside down
} // namespace card_places
void paint_suit(Painter &p, Suit suit, float cx, float cy, float size, uint32_t color, float turned = 0);     // Turned by so many degrees
// `raised` and `focused` give it another edge. `turned` by its middle
void paint_card(Painter &p, float cx, float cy, Extent size, float turned, const std::string &card, bool face_up, uint32_t behind, uint32_t edge = 0, int edge_width = 0);

} // namespace arx
