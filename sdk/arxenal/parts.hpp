#pragma once

#include "controls.hpp"
#include "measures.hpp"
#include "ranges.hpp"

// What a component is made of that offers several things that belong together: ranges, switches and buttons, each with an id of its own
namespace arx {

struct ControlPart {
    std::string ending{};                   // Of its id, after that of the component, such as "-attack"
    std::string label{};                    // What others call it, all of it
    Kind kind = Kind::Range;                // Or Toggle, or Action
    bool enabled = true;                    // By itself. What the app says with set_disabled_parts() goes on top of it
    bool offered = true;                    // To others. A tap for the tempo isn't, as it would come late
    bool primary = false;
    bool on = false;                        // Toggle
    Travel way{};                           // Range, and all that follows
    float value = 0;
    std::string unit{};
    Maybe standard{};
    bool sprung = false;                    // It goes back to that when a hand lets go. The component does it, and this only says so
    Says says{};                            // The app's own words for its value. With them no number of the kit's is written, and nothing at all for a value that they aren't for
    bool off = false;                       // The app says that it can't be changed now, while the others can: Component::set_disabled_parts()
    std::string why{};                      // And why
    std::string name{};                     // What the app calls it where it says that: "attack". Left out: its ending, without the hyphen
};

// The dial goes through places, each of one or more parts. A press on a range takes hold of it, and the next one goes on to the next range of that place, and after the last one it lets go. A press on a switch or a button uses it.
// Marks hold a dial as they do on a slider
class Parted : public Component {
public:
    int places() const { return static_cast<int>(_places.size()); }     // Of its parts
    int stops() const override { return places(); }             // One with more than these puts them after
    bool holds() const override;
    bool can_use(int stop) const override;
    bool lets_go_by_itself() const override { return false; }
    void taken() override { _at = first_usable(0), _leaving = 0; }
    void activate(int stop) override;
    void turned(int steps) override;
    bool next_part() override;
    void describe(std::vector<Affordance> &to) const override;
    const char *id_endings() const override { return _endings.c_str(); }
    bool together() const override { return true; }
    std::optional<PartMark> part_mark(const std::string &part) const override;

protected:
    using Component::Component;
    // All of them, in the order for others, and which of them each place of the dial is for. The dial stays where it was by the first ending of its place
    void set_parts(std::vector<ControlPart> parts, std::vector<std::vector<int>> places);
    virtual void part_changed(int part) = 0;                // A person, or another program, set it: tell the app
    virtual void part_pressed(int) {}
    virtual float kept(int, float value) const { return value; }        // Between its neighbours
    virtual std::string part_says(int, float) const { return {}; }      // In place of a number
    ControlPart &piece(int index) { return _parts[static_cast<size_t>(index)]; }
    const ControlPart &piece(int index) const { return _parts[static_cast<size_t>(index)]; }
    int count() const { return static_cast<int>(_parts.size()); }
    int find(const std::string &ending) const;              // -1 if there is none
    static std::string name_of(const ControlPart &part);    // What the app calls it
    int named(const std::string &part) const;               // The one that it calls so, or -1
    bool put(int index, float value);                       // From a person: calls back if it is another one, and then this may be gone
    bool land(int index, float value);                      // The same with one that is as it is to be
    void set_part(int index, float value);                  // By the app
    void press_part(int index);                             // A toggle or an action
    int place_of(int part) const;                           // -1 if the dial has none for it
    int in_hand() const;                                    // The part that the dial holds, or -1
    bool usable(int index) const { return piece(index).enabled && !piece(index).off; }       // It is there to be changed, as far as that goes by the part alone
    int first_in(int stop) const { return stop >= 0 && stop < places() ? _places[static_cast<size_t>(stop)][0] : -1; }
    std::string written(int index) const;                   // Its value in words, with its unit. Empty if the app has words, and none for this value
    std::string heard(int index) const;                     // The same for who doesn't see it, for whom something has to be there: "not known"
    bool hold_place(int stop);                              // The same for the first part of a place that can be changed
    bool hold_part(int part);                               // A finger took it. False if nothing is to come of that: take_dial()
    Result perform(const std::string &id, const Operation &operation) override;
    void parts_changed() override;
    bool part_is_off(int part) const override { return part >= count() || !usable(part); }

private:
    void mark_parts();                                      // Which of them the app says can't be changed
    int first_usable(int from) const;                       // Of the place that the dial is on, from this one of its parts on. As many as there are if there is none
    float moved(int index, float value) const { return kept(index, piece(index).way.fit(value)); }
    std::vector<ControlPart> _parts;
    std::vector<std::vector<int>> _places;
    std::string _endings;
    bool _made = false;
    int _at = 0, _leaving = 0;                              // Which range of its place is held
};

// Of a field with two ways: around the line that one of them goes along, inside of the field
Component::PartMark line_mark(const Theme &theme, Box field, int x, int y, bool upright);
// Over it: its label, and across from that what it says
void paint_title(Painter &p, const std::string &label, const std::string &value, int width, uint32_t behind, bool strong = false);
int title_height(const Theme &theme, bool there);
// An icon for what plays. The few pixels of a tiny one make a dot of each, so there play, stop and record are drawn as what they are
void paint_sign(Painter &p, const Icon &sign, int cx, int cy, int size, uint32_t ink);

} // namespace arx
