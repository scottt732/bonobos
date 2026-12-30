#pragma once

#include "choose.hpp"
#include "field.hpp"
#include "letters.hpp"
#include "overlay.hpp"

// Text: keys on the screen, and fields to fill in with them or with a dial. letters.hpp has what needs no screen
namespace arx {

struct KeyboardOptions {
    std::string label{};
    std::string id{};
    KeyLayout layout = KeyLayout::Text;
    KeyPage page = KeyPage::Letters;            // What it starts with
    bool secret = false;                        // Others don't get its keys: what is typed is nobody's business
    int width = NATURAL;                        // As wide as the screen has room for
    std::function<void(const std::string &key)> on_key{};       // One letter, or "delete"
    std::function<void()> on_done{};
    bool disabled = false, hidden = false, learning = false;
    std::string why_disabled{};
};

// Letters, numbers and signs. A round screen gets seven beside each other by the alphabet, others ten as on a typewriter. Each
// key is a place for the dial, and a press types it.
class Keyboard final : public Component {
public:
    Keyboard(lv_obj_t *parent, KeyboardOptions options);
    KeyLayout layout() const { return _options.layout; }
    KeyPage page() const { return _page; }
    void show(KeyPage page);
    bool shifted() const { return _shift != Shift::Off; }
    bool caps() const { return _shift == Shift::Caps; }
    void set_shift(bool on);                    // For the next letter
    int stops() const override { return static_cast<int>(_keys.size()); }
    Box stop_box(int stop) const override;
    void activate(int stop) override;
    void describe(std::vector<Affordance> &to) const override;

protected:
    Extent measure(int width) override;
    void paint(Painter &p) override;
    int stop_radius(int stop) const override;
    Result perform(const std::string &id, const Operation &operation) override;

private:
    enum class Shift : uint8_t { Off, Once, Caps };
    struct Placed {
        KeyCap key;
        Box box;
    };
    void said();                                // Others hear of it, unless its keys are a secret
    KeyShape shape() const;
    std::string typed_by(const KeyCap &key) const;     // With shift
    std::string id_of(const KeyCap &key) const;
    void place(int width);
    KeyboardOptions _options;
    KeyPage _page;
    Shift _shift = Shift::Off;                  // The same key goes from one to the next, however long that takes
    std::vector<Placed> _keys;
};
Ref<Keyboard> keyboard(lv_obj_t *parent, KeyboardOptions options);

// What a keyboard in a sheet writes into: a field that is under the sheet
class Typing {
public:
    virtual std::string typed() const = 0;                      // As it is shown above the keys
    virtual std::string typed_name() const = 0;                 // What it is for
    virtual std::string typed_called() const = 0;               // The same for who hears it: never nothing
    virtual std::string typed_note() const = 0;                 // Across from that
    virtual bool typed_fine() const = 0;                        // It can be done with now
    virtual bool typed_ends(int) const { return false; }        // With the caret here it is done without being told
    virtual void take_key(const std::string &key, int &caret) = 0;      // A letter, or "delete". Moves the caret on
    virtual bool take_typed(const std::string &) { return false; }      // All at once, from others
    virtual void take_done() = 0;                               // The sheet is closed by then
    virtual bool typed_secret() const { return false; }         // Others get neither the text nor the keys
    virtual bool typed_hides() const { return typed_secret(); } // It is dots, and can be shown:
    virtual bool typed_shown() const { return true; }
    virtual void show_typed(bool) {}

protected:
    ~Typing() = default;
};
// `on` is the same thing as a component, which may go away while this is open
Ref<Sheet> open_keyboard(Component &on, Typing &typing, KeyLayout layout, int caret, KeyPage page = KeyPage::Letters);

// What fields for text share. By touch, a tap opens the keyboard, with the caret where it was tapped. By dial each letter is a
// part, and so is the free place after the last one: a press holds it, and turning goes through a wheel of letters. The last one
// and the free place can have nothing in them, which is how text gets longer and shorter. A press on the free place while it is
// held and nothing is in it says that the text is done.
class LetterField : public Field, public Typing {
public:
    int parts() const override { return letter_places(); }
    Box stop_box(int stop) const override;
    bool next_part() override;
    using Field::why_not;
    bool is_empty() const override { return known() && _text.empty(); }
    void clear() override { replace({}), set_outside(); }       // Doesn't call back
    void hold_value(const std::string &text) override;
    // From a keyboard that is really there. The letter that the dial is on is where the caret is, and the end if it isn't here
    void enter(const std::string &letter) override;
    void erase() override { enter("delete"); }
    bool enter_key() override;                              // Wherever the caret is, held or not
    void paste(const std::string &text) override;           // Goes in where the caret is. All of what that makes has to be a value
    void type(int caret = -1);                  // Opens the keyboard. -1: at the end
    bool typing() const { return static_cast<bool>(_sheet); }

protected:
    LetterField(lv_obj_t *parent, std::string id, std::string label, const char *what, int width, KeyLayout layout, int most);

    // What fields fill in, besides why_not(text)
    virtual void edited() = 0;                  // A person changed the text: call back
    virtual void finished() {}                  // A person is done, and the text is valid: call back
    virtual bool finishes() const { return true; }      // It has that, so the free place stays when no more fits
    virtual std::string wheel() const { return wheel_of(_layout); }
    virtual std::string normal(const std::string &text) const { return text; }     // As it is kept
    virtual KeyPage first_page() const { return KeyPage::Letters; }
    virtual std::string blank() const { return "_"; }   // While there is nothing in it, and the dial isn't on it
    virtual bool hides() const { return false; }        // Shows dots
    virtual int letter_on() const { return focused_stop() < 0 || on_none() ? -1 : dialed(); }       // The place that the dial is on
    Reason why_it_wont() const override { return why_not(_text); }
    bool empty_by_itself() const override { return true; }
    void begin_again() override { keep({}); }

    int letter_places() const { return LV_MIN(letters::count(_text) + 1, _most + (finishes() ? 1 : 0)); }
    bool set_text(const std::string &text);     // Without calling back
    void begin_with(const std::string &text);   // Also with one that isn't valid. What isn't text at all is left out, and so is what is too much
    std::string shown() const;                  // With dots, if it hides
    void replace(std::string text);
    void keep(std::string text);                // Without telling anybody. What was there is overwritten if it is a secret
    virtual void set_outside() {}               // Somebody else than a person here said what is in it
    virtual void keys_closed() {}

    std::vector<Piece> pieces(bool open) const override;
    void change(int part, int steps, int place) override;
    bool take(const std::string &text) override;
    bool scrolls() const override { return true; }
    void tapped(int x, int y) override;

    std::string typed() const override { return shown(); }
    std::string typed_name() const override { return label(); }
    std::string typed_called() const override { return called(); }
    std::string typed_note() const override
    {
        const Reason why = why_not();
        return why ? why.words : note();
    }
    bool typed_fine() const override { return is_valid(); }
    void take_key(const std::string &key, int &caret) override;
    bool take_typed(const std::string &text) override;
    void take_done() override { finished(); }
    void say_done() override { finished(); }

    std::string _text;
    KeyLayout _layout;
    int _most;                                  // Letters

private:
    int in_view() const;                        // More letters than fit beside each other
    Ref<Sheet> _sheet;
};

// Whether a text will do, and if it won't, a few words about why
struct Verdict {
    bool valid = true;
    std::string why{};
    std::string id{};                           // Of the reason, to translate it or to test for it. Left out: not_valid
};
using Validate = std::function<Verdict(const std::string &text)>;

struct TextFieldOptions {
    std::string label{};
    std::string id{};
    std::optional<std::string> value = "";      // Nothing: nobody knows it
    std::optional<bool> allow_empty{};          // True: there may be none, and a place at the end of the box says so at once. False: there has to be something. Nothing said: there may be none unless it is `required`, and it has no such place
    std::string placeholder{};                  // Shown while there is nothing in it
    int max_length = 0;                         // Letters. 0: 255
    KeyLayout kind = KeyLayout::Text;           // The keyboard, and the dial's wheel. What is valid is for `validate` to say
    Validate validate{};                        // Left out, every text will do
    int width = FILL;
    std::function<void(const std::string &text)> on_change{};           // With each letter, also while it isn't valid yet
    std::function<void(const std::string &text)> on_done{};             // Only with a valid one
    bool required = false, changed = false;
    std::string now{};
    bool disabled = false, hidden = false, learning = false;
    std::string why_disabled{};
};

// One line of text
class TextField final : public LetterField {
public:
    TextField(lv_obj_t *parent, TextFieldOptions options);
    const std::string &value() const { return _text; }
    bool set_value(const std::string &text) { return set_text(text); }  // Doesn't call back. False, and nothing changed, if it isn't valid
    using LetterField::why_not;
    Reason why_not(const std::string &text) const override;

protected:
    void edited() override { call(_options.on_change, _text); }
    void finished() override { call(_options.on_done, _text); }
    std::string blank() const override { return _options.placeholder.empty() ? "_" : _options.placeholder; }
    std::string said() const override { return _text; }
    bool has_note() const override { return static_cast<bool>(_options.validate); }

private:
    TextFieldOptions _options;
};
Ref<TextField> text_field(lv_obj_t *parent, TextFieldOptions options);

struct SecretFieldOptions {
    std::string label{};
    std::string id{};
    std::optional<std::string> value = "";      // Nothing: nobody knows whether there is one
    std::optional<bool> allow_empty{};          // True: there may be none, and a place at the end of the box says so at once. False: there has to be something. Nothing said: there may be none unless it is `required`, and it has no such place
    std::string placeholder{};
    int max_length = 0;                         // Letters. 0: 255
    KeyLayout kind = KeyLayout::Text;
    Validate validate{};
    int width = FILL;
    std::function<void(const std::string &text)> on_change{};
    std::function<void(const std::string &text)> on_done{};
    bool required = false, changed = false;
    std::string now{};
    bool disabled = false, hidden = false, learning = false;
    std::string why_disabled{};
};

// A password: dots, and an eye at the end that shows it. Others only hear whether there is one, and can't count its letters: the document changes when there is
// one and there was none, or when why_not() says something else. They can't set it, and get no keys to type it with. It is overwritten in memory before that is
// freed. What the kit can't overwrite: what the app has itself, and while it is shown what LVGL draws.
class SecretField final : public LetterField {
public:
    SecretField(lv_obj_t *parent, SecretFieldOptions options);
    const std::string &value() const { return _text; }
    bool set_value(const std::string &text);
    using LetterField::why_not;
    Reason why_not(const std::string &text) const override;
    bool shows() const { return _shows; }
    void show(bool shows);                      // Until something else is in it, the keyboard closes, the dial goes elsewhere, or it is disabled or hidden
    void left() override;
    int parts() const override { return letter_places() + 1; }         // The last one is the eye
    Box stop_box(int stop) const override { return known() && stop == letter_places() ? beyond_box() : LetterField::stop_box(stop); }
    bool holds() const override { return !on_eye() && LetterField::holds(); }
    void activate(int stop) override { on_eye() ? show(!_shows) : LetterField::activate(stop); }
    void describe(std::vector<Affordance> &to) const override;

protected:
    ~SecretField() override;
    void edited() override { call_secretly(_options.on_change, _text); }
    void finished() override { call_secretly(_options.on_done, _text); }
    void set_outside() override { show(false); }
    void keys_closed() override { show(false); }
    void lost() override { show(false); }
    std::string now_words() const override;     // Not what it is
    std::string blank() const override { return _options.placeholder.empty() ? "_" : _options.placeholder; }
    bool hides() const override { return !_shows; }
    int letter_on() const override { return on_eye() ? -1 : LetterField::letter_on(); }
    bool has_note() const override { return static_cast<bool>(_options.validate); }
    int beyond() const override;
    void paint_beyond(Painter &p, Box box, uint32_t ground) override;
    void tapped(int x, int y) override;
    Result perform(const std::string &id, const Operation &operation) override;
    bool typed_secret() const override { return true; }
    bool typed_shown() const override { return _shows; }
    void show_typed(bool shows) override { show(shows); }

private:
    bool on_eye() const { return known() && stage()->focused() == this && stage()->focused_stop() == letter_places(); }
    SecretFieldOptions _options;
    bool _shows = false;
};
Ref<SecretField> secret_field(lv_obj_t *parent, SecretFieldOptions options);

struct UnseenFieldOptions {
    std::string label{};
    std::string id{};
    std::optional<bool> entered = false;        // Whether there is one, where it is kept. Nothing: nobody knows
    std::string mark{};                         // The app's mark for the one that there is, another each time that it is set. It is never shown and never told, and goes back to the app as `from`
    std::string value{};                        // What was typed here and that the app hasn't taken yet. The app empties it: was_taken()
    std::optional<bool> allow_empty{};          // As for text_field
    std::string placeholder{};                  // Shown while there is none
    int max_length = 0;                         // Letters. 0: 255
    KeyLayout kind = KeyLayout::Text;
    Validate validate{};
    int width = FILL;
    std::function<void(const std::string &text)> on_change{};           // What is typed here, with each letter
    // Somebody gives a new one, or says that there is to be none: then the text is empty. `from`: the mark of the one that was there when they began, or that they were told of after they had given it before. `entered`: whether there is one now, as far as this goes
    std::function<void(const std::string &text, const std::string &from, bool entered)> on_done{};
    bool required = false, changed = false;
    std::string now{};                          // Any text: there is another one by now. The text isn't shown
    bool disabled = false, hidden = false, learning = false;
    std::string why_disabled{};
};

// A text that is kept elsewhere and never comes here: the app only says whether there is one. What is typed takes its place as a whole. So it can't be shown, as in secret_field, and what is typed can be read while it is.
// Others hear whether there is one, neither its mark nor what is typed
class UnseenField final : public LetterField {
public:
    UnseenField(lv_obj_t *parent, UnseenFieldOptions options);
    const std::string &value() const { return _text; }          // Only what was typed here
    bool set_value(const std::string &text);    // Doesn't call back, nor do the others
    std::optional<bool> entered() const { return _entered; }
    void set_entered(std::optional<bool> entered);
    void set_mark(std::string mark);            // Another one than before: the one that there is was set anew
    bool another() const { return _says_another; }      // There is another one by now than when somebody began with what is typed here
    void was_taken(std::string mark = {});      // The app has what was typed, and this is its mark
    void clear() override;
    bool is_empty() const override { return known() && _text.empty() && _entered == false; }
    using LetterField::why_not;
    Reason why_not(const std::string &text) const override;
    std::string aside_words() const override;
    void describe(std::vector<Affordance> &to) const override;

protected:
    ~UnseenField() override;
    Reason why_it_wont() const override { return _text.empty() ? (_entered == true ? Reason{} : no_value()) : why_not(_text); }
    void has_one() override { begins(_entered.has_value() || !_text.empty(), false); }
    void begin_again() override { _entered.reset(), LetterField::begin_again(), begun_or_not(); }
    void edited() override;
    void finished() override;
    bool take(const std::string &text) override;
    void set_outside() override { begun_or_not(); }
    std::string blank() const override;
    std::vector<Piece> pieces(bool open) const override;
    int letter_on() const override { return _text.empty() && !held() ? -1 : LetterField::letter_on(); }
    bool has_note() const override { return static_cast<bool>(_options.validate); }
    bool now_goes_below() const override { return true; }
    std::string now_words() const override;
    int beyond() const override;
    void paint_beyond(Painter &p, Box box, uint32_t ground) override;
    Result perform(const std::string &id, const Operation &operation) override;
    bool typed_secret() const override { return true; }
    bool typed_hides() const override { return false; }

private:
    void begun_or_not();                        // Whether something is typed here, and since which mark
    void say_another();
    void tell(const std::string &text);
    UnseenFieldOptions _options;
    std::optional<bool> _entered;
    std::string _mark, _began, _from;           // The one now, that when somebody began to type, and the one that goes back to the app
    bool _typing_one = false;                   // Something is typed here
    bool _told = false;                         // And the app was told of it: the next mark that it says is one that they have seen
    bool _says_another = false;
};
Ref<UnseenField> unseen_field(lv_obj_t *parent, UnseenFieldOptions options);

struct SearchFieldOptions {
    std::string label{};
    std::string id{};
    std::optional<std::string> value = "";      // Nothing: nobody knows it
    std::optional<bool> allow_empty{};          // True: there may be none, and a place at the end of the box says so at once. False: there has to be something. Nothing said: there may be none unless it is `required`, and it has no such place
    std::string placeholder = "Search";
    int max_length = 0;                         // Letters. 0: 255
    Ref<List> list{};                           // Shows only what has all the words of the text in its label or detail
    int width = FILL;
    std::function<void(const std::string &text)> on_change{};           // With each letter
    std::function<void(const std::string &text)> on_done{};
    bool required = false, changed = false;
    std::string now{};
    bool disabled = false, hidden = false, learning = false;
    std::string why_disabled{};
};

// A text that a list follows while it is typed
class SearchField final : public LetterField {
public:
    SearchField(lv_obj_t *parent, SearchFieldOptions options);
    const std::string &value() const { return _text; }
    bool set_value(const std::string &text);    // The list follows. Doesn't call back. False, and nothing changed, if it is too long or not text
    void hold_value(const std::string &text) override;
    using LetterField::why_not;
    Reason why_not(const std::string &text) const override;

protected:
    void edited() override;
    void finished() override { call(_options.on_done, _text); }
    std::string blank() const override;
    std::string said() const override { return _text; }
    std::string note() const override;          // How many the list shows
    bool has_note() const override { return static_cast<bool>(_options.list); }
    int aside() const override;
    void paint_aside(Painter &p, Box box, uint32_t ground) override;

private:
    void narrow();
    SearchFieldOptions _options;
};
Ref<SearchField> search_field(lv_obj_t *parent, SearchFieldOptions options);

struct CodeFieldOptions {
    std::string label{};
    std::string id{};
    std::optional<std::string> value = "";      // A code, or half of one: entered(). Nothing: nobody knows it
    std::optional<bool> allow_empty{};          // True: there may be none, and a place at the end of the box says so at once. False: there has to be something. Nothing said: there may be none unless it is `required`, and it has no such place
    int digits = 6;                             // Boxes. Up to 12
    bool letters = false;                       // Also A to Z, always in capitals
    int width = FILL;
    std::function<void(const std::string &text, bool valid)> on_change{};       // With each box, also while it is only half a code: entered()
    std::function<void(const std::string &code)> on_done{};             // All boxes are full
    bool required = false, changed = false;
    std::string now{};
    bool disabled = false, hidden = false, learning = false;
    std::string why_disabled{};
};

// A code of so many digits, such as one for pairing: a box for each. By dial, a press goes on to the next box
class CodeField final : public Field, public Typing {
public:
    CodeField(lv_obj_t *parent, CodeFieldOptions options);
    std::string value() const { return is_full() ? _boxes : std::string(); }    // Empty until it is full
    bool is_empty() const override { return known() && _boxes.find_first_not_of(' ') == std::string::npos; }
    bool is_full() const { return _boxes.find(' ') == std::string::npos; }
    bool set_value(const std::string &text);    // All of it, or empty. Doesn't call back. False, and nothing changed, if it isn't one
    // What is in the boxes: a hyphen for an empty one that others come after, and nothing for those at the end. "12" and "1-3" are half codes
    std::string entered() const;
    void hold_value(const std::string &text) override;      // Also half a code, written like that
    void wrong(std::string why = {});           // Starts over, and says so until something is entered. Left out: "Not right"
    void clear() override { set_value({}); }
    using Field::why_not;
    Reason why_not(const std::string &text) const override;
    int parts() const override { return _options.digits; }
    bool next_part() override;

protected:
    Reason why_it_wont() const override;        // Also while only some boxes are full
    bool empty_by_itself() const override { return true; }
    void begin_again() override { _boxes.assign(static_cast<size_t>(_options.digits), ' '), _why.clear(); }
    std::vector<Piece> pieces(bool open) const override;
    void change(int part, int steps, int place) override;
    Typed enter_part(int part, const std::string &run) override;
    bool is_blank(int part) const override { return _boxes[static_cast<size_t>(part)] == ' '; }
    void empty_part(int part) override { put(part, ' '); }
    void ended() override;
    bool take(const std::string &text) override;
    std::string said() const override;
    bool has_note() const override { return true; }
    bool boxed() const override { return true; }
    bool breaks() const override { return parts() > 8; }
    int row_of(int part, int rows) const override { return part * rows / parts(); }
    void tapped(int x, int y) override;

    std::string typed() const override;
    std::string typed_name() const override { return label(); }
    std::string typed_called() const override { return called(); }
    std::string typed_note() const override { return _why; }
    bool typed_fine() const override { return is_full(); }
    bool typed_ends(int caret) const override { return is_full() && caret == parts(); }
    void take_key(const std::string &key, int &caret) override;
    bool take_typed(const std::string &text) override;
    void take_done() override { ended(); }

private:
    bool put(int part, char letter);            // From a person: calls back. False if it is there already
    std::string wheel() const { return _options.letters ? "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ" : "0123456789"; }
    CodeFieldOptions _options;
    std::string _boxes, _why;                   // A space is an empty one
    Ref<Sheet> _sheet;
};
Ref<CodeField> code_field(lv_obj_t *parent, CodeFieldOptions options);

struct HexFieldOptions {
    std::string label{};
    std::string id{};
    int bytes = 4;                              // Always so many. Up to 32
    std::optional<std::string> value = "";      // In any way that octets::parse() reads. Empty: none if that is allowed, or else zeros. Nothing: nobody knows it
    bool allow_empty = false;                   // There may be none: the empty text is a value like any other then, and a place at the end of the box says so at once
    char separator = 0;                         // ':', '-', ' ', or 0 for none
    int group = 1;                              // Bytes between two separators
    bool by_digit = true;                       // A press on a byte that is held goes on to its second digit. Without it, turning goes
                                                // through all 256 values
    int width = FILL;
    std::function<void(const std::string &text)> on_change{};
    bool required = false, changed = false;
    std::string now{};
    bool disabled = false, hidden = false, learning = false;
    std::string why_disabled{};
};

// Bytes: a key, a colour, an address. By touch the keyboard writes over them, and they count once all are there.
class HexField final : public Field, public Typing {
public:
    HexField(lv_obj_t *parent, HexFieldOptions options);
    std::string value() const { return has_value() ? octets::text(_bytes, _options.separator, _options.group) : std::string(); }
    const octets::Bytes &bytes() const { return _bytes; }
    using Field::why_not;
    Reason why_not(const std::string &text) const override;
    bool set_value(const std::string &text);    // Doesn't call back. False, and nothing changed, if it isn't valid
    void hold_value(const std::string &text) override { text.empty() ? clear() : (void)set_value(text); }
    int parts() const override { return _options.bytes; }

protected:
    std::vector<Piece> pieces(bool open) const override;
    void change(int part, int steps, int place) override;
    Typed enter_part(int part, const std::string &run) override;
    int goes_to(char letter, int part) const override { return letter == ':' || letter == '-' || letter == ' ' ? part + 1 : -1; }
    bool take(const std::string &text) override;
    std::string said() const override { return value(); }
    std::string note() const override;
    bool has_note() const override { return true; }
    bool breaks() const override { return _options.bytes > 1; }
    int row_of(int part, int rows) const override;
    int places(int) const override { return _options.by_digit ? 2 : 0; }
    void tapped(int x, int y) override;

    std::string typed() const override { return _draft; }
    std::string typed_name() const override { return label(); }
    std::string typed_called() const override { return called(); }
    std::string typed_note() const override { return word("digits_of", {{"n", std::to_string(_draft.size())}, {"all", std::to_string(2 * _options.bytes)}}); }
    bool typed_fine() const override { return static_cast<int>(_draft.size()) == 2 * _options.bytes; }
    void take_key(const std::string &key, int &caret) override;
    bool take_typed(const std::string &text) override;
    void take_done() override { take(_draft); }

private:
    void begin_again() override { _bytes.assign(static_cast<size_t>(_options.bytes), 0); }
    HexFieldOptions _options;
    octets::Bytes _bytes;
    std::string _draft;                         // Digits, while the keyboard is open
    Ref<Sheet> _sheet;
};
Ref<HexField> hex_field(lv_obj_t *parent, HexFieldOptions options);

} // namespace arx
