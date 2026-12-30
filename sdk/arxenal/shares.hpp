#pragma once

#include "display.hpp"

// How a whole is divided, and how something is
namespace arx {

struct Share {
    std::string label{};
    float value = 0;
    std::string id{};                       // Made from the label if left out
};

struct SharesOptions {
    std::string label{};
    std::vector<Share> shares{};
    float total = 0;                        // What all of it is. Less than the shares together: just them. What is left stays empty
    float step = 1;                         // How exact values are written
    std::string unit{};
    bool legend = true;                     // What each is, below. It is read out in any case
    int size = 0;                           // Of a ring across. 0: 200 pixels on a 466 pixel screen
    int width = FILL;
};

// What the two share. Each part has a colour, and the legend has them in the same order. They only show, as all of it is there at once
class Shares : public Component {
public:
    void set_shares(std::vector<Share> shares);
    std::string reads() const override;     // "Disk: Photos 40 GB, 33%"

protected:
    Shares(lv_obj_t *parent, const char *name, SharesOptions options, bool ring);
    Extent measure(int width) override;
    void paint(Painter &p) override;
    int reach() const override { return theme().metrics.tiny ? 2 : theme().px(8); }

private:
    float sum() const;
    float whole() const { return LV_MAX(sum(), _options.total); }
    uint32_t color(size_t index) const;
    std::string percent(float value) const;
    std::string text(float value) const { return number_text(value, _options.step, _options.unit); }
    int head() const;
    int picture(int width) const;
    void paint_ring(Painter &p, Box box) const;
    void paint_bar(Painter &p, Box box) const;
    SharesOptions _options;
    bool _ring;
};

// As a ring, with the sum of them in it
class Donut final : public Shares {
public:
    Donut(lv_obj_t *parent, SharesOptions options) : Shares(parent, "donut", std::move(options), true) {}
};
Ref<Donut> donut(lv_obj_t *parent, SharesOptions options);

// As one bar: what fills a disk
class UsageBar final : public Shares {
public:
    UsageBar(lv_obj_t *parent, SharesOptions options) : Shares(parent, "usage-bar", std::move(options), false) {}
};
Ref<UsageBar> usage_bar(lv_obj_t *parent, SharesOptions options);

struct StatusDotOptions {
    std::string text{};                     // "Connected". A colour alone says nothing to many
    Tone tone = Tone::Success;
    bool hollow = false;                    // For what is off, or isn't known
};

// A dot with a colour, and a word
class StatusDot final : public Component {
public:
    StatusDot(lv_obj_t *parent, StatusDotOptions options);
    void set(std::string text, Tone tone, bool hollow = false);
    std::string reads() const override { return _options.text; }

protected:
    Extent measure(int width) override;
    void paint(Painter &p) override;
    int reach() const override { return theme().metrics.tiny ? 2 : theme().px(8); }

private:
    StatusDotOptions _options;
};
Ref<StatusDot> status_dot(lv_obj_t *parent, StatusDotOptions options);

} // namespace arx
