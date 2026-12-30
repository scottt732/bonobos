// Written by test/a2ui_table.py out of the catalogue: run.sh a2ui. Not by hand
#include "a2ui_make.hpp"

namespace arx::a2ui {

#define F(name) m.read(#name, o.name)

void fill(Maker &m, Choice &o) { F(id); F(label); F(icon); }
void fill(Maker &m, Mark &o) { F(value); F(word); F(at); }
void fill(Maker &m, GridCell &o) { F(row); F(column); F(on); F(amount); F(color); F(held); }
void fill(Maker &m, Band &o) { F(to); F(tone); }
void fill(Maker &m, Point &o) { F(label); F(value); F(id); }
void fill(Maker &m, ChartSeries &o) { F(label); F(values); F(tone); F(step); F(unit); F(least_step); }
void fill(Maker &m, Share &o) { F(label); F(value); F(id); }
void fill(Maker &m, KeyValue &o) { F(label); F(value); F(id); }
void fill(Maker &m, BadgeOptions &o) { F(text); F(tone); F(variant); }
void fill(Maker &m, MenuItem &o) { F(label); F(icon); F(tone); F(on_press); F(id); }
void fill(Maker &m, ListItem &o) { F(id); F(label); F(detail); F(icon); F(tone); F(chosen); }
void fill(Maker &m, TreeNode &o) { F(id); F(label); F(parent); F(icon); F(detail); }
void fill(Maker &m, TransferItem &o) { F(id); F(label); }
void fill(Maker &m, Unit &o) { F(label); F(id); F(factor); F(offset); F(step); }
void fill(Maker &m, DialogButton &o) { F(label); F(tone); F(on_press); F(id); }
void fill(Maker &m, Zone &o) { F(from); F(to); F(word); F(tone); }
void fill(Maker &m, measures::Sample &o) { F(at); F(value); }
void fill(Maker &m, TankMark &o) { F(at); F(label); }
void fill(Maker &m, Swatch &o) { F(color); F(name); }
void fill(Maker &m, EnvelopeStage &o) { F(id); F(label); F(time); F(level); F(fixed); F(curve); F(default_time); F(default_level); F(place); F(steps); F(default_place); F(level_steps); F(time_says); F(level_says); }
void fill(Maker &m, SequencerStep &o) { F(row); F(step); F(on); F(amount); }
void fill(Maker &m, RollNote &o) { F(id); F(note); F(at); F(length); F(velocity); }
void fill(Maker &m, Clip &o) { F(track); F(scene); F(name); F(state); F(color); }
void fill(Maker &m, LaneNote &o) { F(id); F(note); F(at); F(length); F(hand); F(state); F(color); }
void fill(Maker &m, XyTarget &o) { F(id); F(label); F(value); F(min); F(max); F(step); F(unit); F(marks); F(scale); F(steps); F(default_value); F(says); }
void fill(Maker &m, SurfacePad &o) { F(id); F(label); F(lit); F(color); F(note); }
void fill(Maker &m, SurfaceFader &o) { F(id); F(label); F(value); F(color); }
void fill(Maker &m, MidiEvent &o) { F(kind); F(channel); F(number); F(value); F(at); F(port); }
void fill(Maker &m, HandCard &o) { F(id); F(card); F(face_up); }
void fill(Maker &m, DisabledPart &o) { F(part); F(why); }
void fill(Maker &m, PartName &o) { F(part); F(name); F(letter); }
void fill(Maker &m, Said &o) { F(value); F(text); }
static void fill_page(Maker &m, PageOptions &o) { F(title); F(gap); F(centered); F(height); }
static Component *make_page(Maker &m, Component *was) { PageOptions o; fill_page(m, o); if (was) { auto &c = static_cast<Page &>(*was); if (m.changed({"title"})) { c.set_title(o.title); } return was; } return page(m.in, std::move(o)).get(); }
static void fill_button(Maker &m, ButtonOptions &o) { F(label); F(id); F(icon); F(variant); F(tone); F(size); F(width); F(primary); F(on_press); F(loading); F(disabled); F(hidden); F(learning); F(why_disabled); }
static Component *make_button(Maker &m, Component *was) { ButtonOptions o; fill_button(m, o); if (was) { auto &c = static_cast<Button &>(*was); if (m.changed({"icon"})) { c.set_icon(o.icon); } if (m.changed({"loading"})) { c.set_loading(o.loading); } return was; } return button(m.in, std::move(o)).get(); }
static void fill_segmented(Maker &m, SegmentedOptions &o) { F(label); F(id); F(choices); F(chosen); F(size); F(width); F(on_change); F(reset_to); F(changed); F(now); F(disabled); F(hidden); F(learning); F(why_disabled); }
static Component *make_segmented(Maker &m, Component *was) { SegmentedOptions o; fill_segmented(m, o); if (was) { auto &c = static_cast<Segmented &>(*was); bool anew = false; if (m.changed({"choices"})) { anew = true, c.set_choices(o.choices); } if (m.changed({"chosen"}) || anew) { c.choose(o.chosen); } return was; } return segmented(m.in, std::move(o)).get(); }
static void fill_toggle(Maker &m, SwitchOptions &o) { F(label); F(id); F(on); F(shows_label); F(width); F(on_change); F(reset_to); F(passing); F(changed); F(now); F(disabled); F(hidden); F(learning); F(why_disabled); }
static Component *make_toggle(Maker &m, Component *was) { SwitchOptions o; fill_toggle(m, o); if (was) { auto &c = static_cast<Switch &>(*was); if (m.changed({"on"})) { o.on ? c.set_on(*o.on) : c.set_unknown(); } return was; } return toggle(m.in, std::move(o)).get(); }
static void fill_checkbox(Maker &m, CheckboxOptions &o) { F(label); F(id); F(on); F(width); F(on_change); F(reset_to); F(passing); F(changed); F(now); F(disabled); F(hidden); F(learning); F(why_disabled); }
static Component *make_checkbox(Maker &m, Component *was) { CheckboxOptions o; fill_checkbox(m, o); if (was) { auto &c = static_cast<Checkbox &>(*was); if (m.changed({"on"})) { c.set_on(o.on); } return was; } return checkbox(m.in, std::move(o)).get(); }
static void fill_radio(Maker &m, RadioOptions &o) { F(label); F(id); F(choices); F(chosen); F(width); F(on_change); F(reset_to); F(changed); F(now); F(disabled); F(hidden); F(learning); F(why_disabled); }
static Component *make_radio(Maker &m, Component *was) { RadioOptions o; fill_radio(m, o); if (was) { auto &c = static_cast<Radio &>(*was); bool anew = false; if (m.changed({"choices"})) { anew = true, c.set_choices(o.choices); } if (m.changed({"chosen"}) || anew) { c.choose(o.chosen); } return was; } return radio(m.in, std::move(o)).get(); }
static void fill_chip(Maker &m, ChipOptions &o) { F(label); F(id); F(icon); F(on); F(width); F(on_change); F(reset_to); F(passing); F(changed); F(now); F(disabled); F(hidden); F(learning); F(why_disabled); }
static Component *make_chip(Maker &m, Component *was) { ChipOptions o; fill_chip(m, o); if (was) { auto &c = static_cast<Chip &>(*was); if (m.changed({"on"})) { c.set_on(o.on); } return was; } return chip(m.in, std::move(o)).get(); }
static void fill_slider(Maker &m, SliderOptions &o) { F(label); F(id); F(value); F(min); F(max); F(step); F(unit); F(icon); F(fill); F(fill_from); F(width); F(on_change); F(marks); F(scale); F(steps); F(default_value); F(says); F(only_says); F(passing); F(must_reach); F(changed); F(now); F(disabled); F(hidden); F(learning); F(why_disabled); }
static Component *make_slider(Maker &m, Component *was) { SliderOptions o; fill_slider(m, o); if (was) { auto &c = static_cast<Slider &>(*was); bool anew = false; if (m.changed({"min", "max", "step"})) { anew = true, c.set_range(o.min, o.max, o.step); } if (m.changed({"must_reach"})) { anew = true, c.set_must_reach(o.must_reach); } if (m.changed({"marks"})) { anew = true, c.set_marks(o.marks); } if (m.changed({"says", "only_says"})) { anew = true, c.set_says(o.says, o.only_says); } if (m.changed({"value"}) || anew) { o.value ? c.set_value(*o.value) : c.set_unknown(); } return was; } return slider(m.in, std::move(o)).get(); }
static void fill_fader(Maker &m, FaderOptions &o) { F(label); F(id); F(value); F(min); F(max); F(step); F(unit); F(length); F(ruler); F(shows_value); F(shows_label); F(tone); F(fill); F(fill_from); F(width); F(sprung); F(pickup); F(takes_hold); F(on_change); F(on_control); F(marks); F(scale); F(steps); F(default_value); F(says); F(only_says); F(passing); F(must_reach); F(changed); F(now); F(disabled); F(hidden); F(learning); F(why_disabled); }
static Component *make_fader(Maker &m, Component *was) { FaderOptions o; fill_fader(m, o); if (was) { auto &c = static_cast<Fader &>(*was); bool anew = false; if (m.changed({"min", "max", "step"})) { anew = true, c.set_range(o.min, o.max, o.step); } if (m.changed({"takes_hold"})) { anew = true, c.set_takes_hold(o.takes_hold); } if (m.changed({"must_reach"})) { anew = true, c.set_must_reach(o.must_reach); } if (m.changed({"marks"})) { anew = true, c.set_marks(o.marks); } if (m.changed({"says", "only_says"})) { anew = true, c.set_says(o.says, o.only_says); } if (m.changed({"value"}) || anew) { o.value ? c.set_value(*o.value) : c.set_unknown(); } return was; } return fader(m.in, std::move(o)).get(); }
static void fill_range_slider(Maker &m, RangeSliderOptions &o) { F(label); F(id); F(low); F(high); F(min); F(max); F(step); F(unit); F(width); F(on_change); F(low_says); F(high_says); F(changed); F(now); F(disabled); F(hidden); F(learning); F(why_disabled); F(disabled_parts); F(part_names); }
static Component *make_range_slider(Maker &m, Component *was) { RangeSliderOptions o; fill_range_slider(m, o); if (was) { auto &c = static_cast<RangeSlider &>(*was); if (m.changed({"low", "high"})) { c.set(o.low, o.high); } if (m.changed({"low_says"})) { c.set_low_says(o.low_says); } if (m.changed({"high_says"})) { c.set_high_says(o.high_says); } return was; } return range_slider(m.in, std::move(o)).get(); }
static void fill_dial(Maker &m, DialOptions &o) { F(label); F(id); F(value); F(min); F(max); F(step); F(unit); F(icon); F(size); F(tone); F(shows_label); F(endless); F(lets_through); F(fill); F(fill_from); F(sprung); F(pickup); F(takes_hold); F(on_change); F(marks); F(scale); F(steps); F(default_value); F(says); F(only_says); F(passing); F(must_reach); F(changed); F(now); F(disabled); F(hidden); F(learning); F(why_disabled); }
static Component *make_dial(Maker &m, Component *was) { DialOptions o; fill_dial(m, o); if (was) { auto &c = static_cast<Dial &>(*was); bool anew = false; if (m.changed({"min", "max", "step"})) { anew = true, c.set_range(o.min, o.max, o.step); } if (m.changed({"takes_hold"})) { anew = true, c.set_takes_hold(o.takes_hold); } if (m.changed({"must_reach"})) { anew = true, c.set_must_reach(o.must_reach); } if (m.changed({"marks"})) { anew = true, c.set_marks(o.marks); } if (m.changed({"says", "only_says"})) { anew = true, c.set_says(o.says, o.only_says); } if (m.changed({"value"}) || anew) { o.value ? c.set_value(*o.value) : c.set_unknown(); } return was; } return dial(m.in, std::move(o)).get(); }
static void fill_number(Maker &m, NumberOptions &o) { F(label); F(id); F(value); F(min); F(max); F(step); F(unit); F(width); F(on_change); F(marks); F(scale); F(steps); F(default_value); F(says); F(only_says); F(passing); F(must_reach); F(changed); F(now); F(disabled); F(hidden); F(learning); F(why_disabled); }
static Component *make_number(Maker &m, Component *was) { NumberOptions o; fill_number(m, o); if (was) { auto &c = static_cast<Number &>(*was); bool anew = false; if (m.changed({"min", "max", "step"})) { anew = true, c.set_range(o.min, o.max, o.step); } if (m.changed({"must_reach"})) { anew = true, c.set_must_reach(o.must_reach); } if (m.changed({"marks"})) { anew = true, c.set_marks(o.marks); } if (m.changed({"says", "only_says"})) { anew = true, c.set_says(o.says, o.only_says); } if (m.changed({"value"}) || anew) { o.value ? c.set_value(*o.value) : c.set_unknown(); } return was; } return number(m.in, std::move(o)).get(); }
static void fill_rating(Maker &m, RatingOptions &o) { F(label); F(id); F(value); F(max); F(icon); F(on_change); F(changed); F(now); F(disabled); F(hidden); F(learning); F(why_disabled); }
static Component *make_rating(Maker &m, Component *was) { RatingOptions o; fill_rating(m, o); if (was) { auto &c = static_cast<Rating &>(*was); if (m.changed({"value"})) { c.set_value(o.value); } return was; } return rating(m.in, std::move(o)).get(); }
static void fill_cell(Maker &m, CellOptions &o) { F(label); F(id); F(on); F(amount); F(two_sided); F(step); F(tone); F(color); F(held); F(size); F(width); F(height); F(momentary); F(amount_marks); F(amount_reset_to); F(amount_ending); F(on_change); F(on_amount); F(on_hold); F(on_press); F(amount_says); F(changed); F(now); F(disabled); F(hidden); F(learning); F(why_disabled); F(disabled_parts); F(part_names); }
static Component *make_cell(Maker &m, Component *was) { CellOptions o; fill_cell(m, o); if (was) { auto &c = static_cast<Cell &>(*was); if (m.changed({"on", "amount"})) { c.set(o.on, o.amount); } if (m.changed({"held"})) { c.set_held(o.held); } if (m.changed({"amount_says"})) { c.set_amount_says(o.amount_says); } return was; } return cell(m.in, std::move(o)).get(); }
static void fill_cell_grid(Maker &m, CellGridOptions &o) { F(label); F(id); F(rows); F(columns); F(cells); F(two_sided); F(step); F(tone); F(size); F(width); F(amount_marks); F(amount_reset_to); F(amount_ending); F(on_change); F(on_amount); F(on_hold); F(changed); F(now); F(disabled); F(hidden); F(learning); F(why_disabled); }
static Component *make_cell_grid(Maker &m, Component *was) { CellGridOptions o; fill_cell_grid(m, o); if (was) { auto &c = static_cast<CellGrid &>(*was); bool anew = false; if (m.changed({"rows", "columns"})) { anew = true, c.set_names(o.rows, o.columns); } if (m.changed({"cells"}) || anew) { c.set_cells(o.cells); } return was; } return cell_grid(m.in, std::move(o)).get(); }
static void fill_progress(Maker &m, ProgressOptions &o) { F(label); F(value); F(tone); F(width); }
static Component *make_progress(Maker &m, Component *was) { ProgressOptions o; fill_progress(m, o); if (was) { auto &c = static_cast<Progress &>(*was); if (m.changed({"value"})) { c.set(o.value); } return was; } return progress(m.in, std::move(o)).get(); }
static void fill_progress_ring(Maker &m, ProgressRingOptions &o) { F(value); F(text); F(tone); F(size); }
static Component *make_progress_ring(Maker &m, Component *was) { ProgressRingOptions o; fill_progress_ring(m, o); if (was) { auto &c = static_cast<ProgressRing &>(*was); bool anew = false; if (m.changed({"text"})) { anew = true, c.set_text(o.text); } if (m.changed({"value"}) || anew) { c.set(o.value); } return was; } return progress_ring(m.in, std::move(o)).get(); }
static void fill_gauge(Maker &m, GaugeOptions &o) { F(label); F(value); F(min); F(max); F(step); F(unit); F(bands); F(size); }
static Component *make_gauge(Maker &m, Component *was) { GaugeOptions o; fill_gauge(m, o); if (was) { auto &c = static_cast<Gauge &>(*was); if (m.changed({"value"})) { c.set(o.value); } return was; } return gauge(m.in, std::move(o)).get(); }
static void fill_stat(Maker &m, StatOptions &o) { F(label); F(value); F(unit); F(change); F(change_tone); F(trend); F(icon); F(width); }
static Component *make_stat(Maker &m, Component *was) { StatOptions o; fill_stat(m, o); if (was) { auto &c = static_cast<Stat &>(*was); if (m.changed({"value", "change", "change_tone"})) { c.set(o.value, o.change, o.change_tone); } if (m.changed({"trend"})) { c.set_trend(o.trend); } return was; } return stat(m.in, std::move(o)).get(); }
static void fill_sparkline(Maker &m, SparklineOptions &o) { F(label); F(values); F(marked); F(step); F(least_step); F(unit); F(bars); F(tone); F(width); F(height); }
static Component *make_sparkline(Maker &m, Component *was) { SparklineOptions o; fill_sparkline(m, o); if (was) { auto &c = static_cast<Sparkline &>(*was); if (m.changed({"values"})) { c.set(o.values); } return was; } return sparkline(m.in, std::move(o)).get(); }
static void fill_reading(Maker &m, ReadingOptions &o) { F(label); F(id); F(value); F(text); F(step); F(unit); F(past); F(least_step); F(tone); F(width); }
static Component *make_reading(Maker &m, Component *was) { ReadingOptions o; fill_reading(m, o); if (was) { auto &c = static_cast<Reading &>(*was); if (m.changed({"value", "text"})) { if (o.value && !o.text.empty()) { m.changes.emplace_back("value"); } else if (o.text.empty()) { c.set(o.value); } else { c.set_text(o.text); } } if (m.changed({"past"})) { c.set_past(o.past); } return was; } return reading(m.in, std::move(o)).get(); }
static void fill_line_chart(Maker &m, LineChartOptions &o) { F(label); F(id); F(points); F(series); F(point); F(min); F(max); F(step); F(least_step); F(unit); F(own_scales); F(filled); F(tone); F(width); F(height); F(on_change); F(disabled); F(hidden); F(learning); F(why_disabled); }
static Component *make_line_chart(Maker &m, Component *was) { LineChartOptions o; fill_line_chart(m, o); if (was) { auto &c = static_cast<LineChart &>(*was); bool anew = false; if (m.changed({"series", "points"})) { anew = true, c.set_series(o.series, o.points); } if (m.changed({"points"})) { anew = true, c.set_points(o.points); } if (m.changed({"point"}) || anew) { c.show(o.point); } return was; } return line_chart(m.in, std::move(o)).get(); }
static void fill_bar_chart(Maker &m, BarChartOptions &o) { F(label); F(id); F(points); F(point); F(min); F(max); F(step); F(unit); F(tone); F(width); F(height); F(on_change); F(disabled); F(hidden); F(learning); F(why_disabled); }
static Component *make_bar_chart(Maker &m, Component *was) { BarChartOptions o; fill_bar_chart(m, o); if (was) { auto &c = static_cast<BarChart &>(*was); bool anew = false; if (m.changed({"points"})) { anew = true, c.set_points(o.points); } if (m.changed({"point"}) || anew) { c.show(o.point); } return was; } return bar_chart(m.in, std::move(o)).get(); }
static void fill_level_meter(Maker &m, LevelMeterOptions &o) { F(label); F(value); F(peak); F(min); F(max); F(step); F(unit); F(bands); F(tone); F(width); }
static Component *make_level_meter(Maker &m, Component *was) { LevelMeterOptions o; fill_level_meter(m, o); if (was) { auto &c = static_cast<LevelMeter &>(*was); if (m.changed({"value", "peak"})) { c.set(o.value, o.peak); } return was; } return level_meter(m.in, std::move(o)).get(); }
static void fill_range_bar(Maker &m, RangeBarOptions &o) { F(label); F(value); F(low); F(high); F(min); F(max); F(step); F(unit); F(tone); F(outside); F(width); }
static Component *make_range_bar(Maker &m, Component *was) { RangeBarOptions o; fill_range_bar(m, o); if (was) { auto &c = static_cast<RangeBar &>(*was); if (m.changed({"value"})) { c.set(o.value); } return was; } return range_bar(m.in, std::move(o)).get(); }
static void fill_donut(Maker &m, SharesOptions &o) { F(label); F(shares); F(total); F(step); F(unit); F(legend); F(size); F(width); }
static Component *make_donut(Maker &m, Component *was) { SharesOptions o; fill_donut(m, o); if (was) { auto &c = static_cast<Donut &>(*was); if (m.changed({"shares"})) { c.set_shares(o.shares); } return was; } return donut(m.in, std::move(o)).get(); }
static void fill_usage_bar(Maker &m, SharesOptions &o) { F(label); F(shares); F(total); F(step); F(unit); F(legend); F(size); F(width); }
static Component *make_usage_bar(Maker &m, Component *was) { SharesOptions o; fill_usage_bar(m, o); if (was) { auto &c = static_cast<UsageBar &>(*was); if (m.changed({"shares"})) { c.set_shares(o.shares); } return was; } return usage_bar(m.in, std::move(o)).get(); }
static void fill_badge(Maker &m, BadgeOptions &o) { F(text); F(tone); F(variant); }
static Component *make_badge(Maker &m, Component *was) { BadgeOptions o; fill_badge(m, o); if (was) { auto &c = static_cast<Badge &>(*was); if (m.changed({"text"})) { c.set_text(o.text); } return was; } return badge(m.in, std::move(o)).get(); }
static void fill_avatar(Maker &m, AvatarOptions &o) { F(name); F(icon); F(picture); F(size); F(tone); F(dot); }
static Component *make_avatar(Maker &m, Component *was) { AvatarOptions o; fill_avatar(m, o); if (was) { auto &c = static_cast<Avatar &>(*was); if (m.changed({"picture"})) { c.set_picture(o.picture); } if (m.changed({"dot"})) { c.set_dot(o.dot); } return was; } return avatar(m.in, std::move(o)).get(); }
static void fill_card(Maker &m, CardOptions &o) { F(title); F(text); F(icon); F(id); F(gap); F(flush); F(on_press); F(disabled); F(hidden); F(learning); F(why_disabled); }
static Component *make_card(Maker &m, Component *was) { CardOptions o; fill_card(m, o); if (was) { auto &c = static_cast<Card &>(*was); if (m.changed({"text"})) { c.set_text(o.text); } return was; } return card(m.in, std::move(o)).get(); }
static void fill_row(Maker &m, RowOptions &o) { F(label); F(detail); F(value); F(id); F(icon); F(avatar); F(tone); F(trailing); F(on); F(on_press); F(on_change); F(changed); F(now); F(disabled); F(hidden); F(learning); F(why_disabled); }
static Component *make_row(Maker &m, Component *was) { RowOptions o; fill_row(m, o); if (was) { auto &c = static_cast<Row &>(*was); bool anew = false; if (m.changed({"detail"})) { anew = true, c.set_detail(o.detail); } if (m.changed({"on"})) { anew = true, c.set_on(o.on); } if (m.changed({"value"}) || anew) { c.set_value(o.value); } return was; } return row(m.in, std::move(o)).get(); }
static void fill_text(Maker &m, TextOptions &o) { F(text); F(muted); F(title); F(align); F(max_lines); F(width); }
static Component *make_text(Maker &m, Component *was) { TextOptions o; fill_text(m, o); if (was) { auto &c = static_cast<Text &>(*was); if (m.changed({"text"})) { c.set_text(o.text); } if (m.changed({"max_lines"})) { c.set_max_lines(o.max_lines); } return was; } return text(m.in, std::move(o)).get(); }
static void fill_marquee(Maker &m, MarqueeOptions &o) { F(text); F(muted); F(title); F(align); F(speed); F(moves); F(width); m.clock(o); }
static Component *make_marquee(Maker &m, Component *was) { MarqueeOptions o; fill_marquee(m, o); if (was) { auto &c = static_cast<Marquee &>(*was); if (m.changed({"text"})) { c.set_text(o.text); } if (m.changed({"moves"})) { c.set_moves(o.moves); } return was; } return marquee(m.in, std::move(o)).get(); }
static void fill_alert(Maker &m, AlertOptions &o) { F(title); F(text); F(id); F(tone); F(icon); F(can_close); F(on_close); F(disabled); F(hidden); F(learning); F(why_disabled); }
static Component *make_alert(Maker &m, Component *was) { AlertOptions o; fill_alert(m, o); if (was) { auto &c = static_cast<Alert &>(*was); if (m.changed({"title", "text"})) { c.set(o.title, o.text); } return was; } return alert(m.in, std::move(o)).get(); }
static void fill_empty(Maker &m, EmptyOptions &o) { F(icon); F(title); F(text); F(action); F(on_action); }
static Component *make_empty(Maker &m, Component *) { EmptyOptions o; fill_empty(m, o); return empty(m.in, std::move(o)).get(); }
static void fill_table(Maker &m, TableOptions &o) { F(head); F(rows); F(align); F(width); }
static Component *make_table(Maker &m, Component *was) { TableOptions o; fill_table(m, o); if (was) { auto &c = static_cast<Table &>(*was); if (m.changed({"rows"})) { c.set_rows(o.rows); } return was; } return table(m.in, std::move(o)).get(); }
static void fill_qr_code(Maker &m, QrCodeOptions &o) { F(label); F(text); F(level); F(size); }
static Component *make_qr_code(Maker &m, Component *was) { QrCodeOptions o; fill_qr_code(m, o); if (was) { auto &c = static_cast<QrCode &>(*was); if (m.changed({"text"})) { c.set_text(o.text); } return was; } return qr_code(m.in, std::move(o)).get(); }
static void fill_log_view(Maker &m, LogViewOptions &o) { F(label); F(id); F(lines); F(rows); F(most); F(width); F(disabled); F(hidden); F(learning); F(why_disabled); }
static Component *make_log_view(Maker &m, Component *was) { LogViewOptions o; fill_log_view(m, o); if (was) { auto &c = static_cast<LogView &>(*was); if (m.changed({"lines"})) { m.lines(c, o.lines); } return was; } return log_view(m.in, std::move(o)).get(); }
static void fill_key_values(Maker &m, KeyValuesOptions &o) { F(title); F(rows); F(width); }
static Component *make_key_values(Maker &m, Component *was) { KeyValuesOptions o; fill_key_values(m, o); if (was) { auto &c = static_cast<KeyValues &>(*was); if (m.changed({"rows"})) { c.set_rows(o.rows); } return was; } return key_values(m.in, std::move(o)).get(); }
static void fill_code_block(Maker &m, CodeBlockOptions &o) { F(label); F(id); F(text); F(rows); F(numbers); F(width); F(disabled); F(hidden); F(learning); F(why_disabled); }
static Component *make_code_block(Maker &m, Component *was) { CodeBlockOptions o; fill_code_block(m, o); if (was) { auto &c = static_cast<CodeBlock &>(*was); if (m.changed({"text"})) { c.set_text(o.text); } return was; } return code_block(m.in, std::move(o)).get(); }
static void fill_badge_row(Maker &m, BadgeRowOptions &o) { F(label); F(badges); F(most); F(align); F(width); }
static Component *make_badge_row(Maker &m, Component *was) { BadgeRowOptions o; fill_badge_row(m, o); if (was) { auto &c = static_cast<BadgeRow &>(*was); if (m.changed({"badges"})) { c.set_badges(o.badges); } return was; } return badge_row(m.in, std::move(o)).get(); }
static void fill_step_progress(Maker &m, StepProgressOptions &o) { F(steps); F(step); F(value); F(tone); F(width); }
static Component *make_step_progress(Maker &m, Component *was) { StepProgressOptions o; fill_step_progress(m, o); if (was) { auto &c = static_cast<StepProgress &>(*was); if (m.changed({"step", "value"})) { c.set(o.step, o.value); } return was; } return step_progress(m.in, std::move(o)).get(); }
static void fill_status_dot(Maker &m, StatusDotOptions &o) { F(text); F(tone); F(hollow); }
static Component *make_status_dot(Maker &m, Component *was) { StatusDotOptions o; fill_status_dot(m, o); if (was) { auto &c = static_cast<StatusDot &>(*was); if (m.changed({"text", "tone", "hollow"})) { c.set(o.text, o.tone, o.hollow); } return was; } return status_dot(m.in, std::move(o)).get(); }
static void fill_tabs(Maker &m, TabsOptions &o) { F(label); F(id); F(choices); F(chosen); F(width); F(on_change); F(disabled); F(hidden); F(learning); F(why_disabled); }
static Component *make_tabs(Maker &m, Component *was) { TabsOptions o; fill_tabs(m, o); if (was) { auto &c = static_cast<Tabs &>(*was); bool anew = false; if (m.changed({"choices"})) { anew = true, c.set_choices(o.choices); } if (m.changed({"chosen"}) || anew) { c.choose(o.chosen); } return was; } return tabs(m.in, std::move(o)).get(); }
static void fill_carousel(Maker &m, CarouselOptions &o) { F(label); F(id); F(width); F(height); F(on_change); F(chosen); F(disabled); F(hidden); F(learning); F(why_disabled); }
static Component *make_carousel(Maker &m, Component *was) { CarouselOptions o; fill_carousel(m, o); if (was) { auto &c = static_cast<Carousel &>(*was); if (m.changed({"chosen"})) { c.show(o.chosen); } return was; } return carousel(m.in, std::move(o)).get(); }
static void fill_list(Maker &m, ListOptions &o) { F(title); F(id); F(focused); F(on_pick); F(on_focus); F(disabled); F(hidden); F(learning); F(why_disabled); m.item(o); }
static Component *make_list(Maker &m, Component *was) { ListOptions o; fill_list(m, o); if (was) { auto &c = static_cast<List &>(*was); if (m.changed({"items"})) { c.set_item(o.item), c.set_count(o.count); } return was; } return list(m.in, std::move(o)).get(); }
static void fill_wheel(Maker &m, WheelOptions &o) { F(label); F(id); F(items); F(ids); F(chosen); F(rows); F(loops); F(width); F(on_change); F(reset_to); F(changed); F(now); F(disabled); F(hidden); F(learning); F(why_disabled); m.item(o); }
static Component *make_wheel(Maker &m, Component *was) { WheelOptions o; fill_wheel(m, o); if (was) { auto &c = static_cast<Wheel &>(*was); bool anew = false; if (m.changed({"items", "ids"})) { anew = true, c.set_items(o.items, o.ids); } if (m.changed({"chosen"}) || anew) { c.choose(o.chosen); } return was; } return wheel(m.in, std::move(o)).get(); }
static void fill_select(Maker &m, SelectOptions &o) { F(label); F(id); F(choices); F(chosen); F(hint); F(width); F(on_change); F(changed); F(now); F(disabled); F(hidden); F(learning); F(why_disabled); }
static Component *make_select(Maker &m, Component *was) { SelectOptions o; fill_select(m, o); if (was) { auto &c = static_cast<Select &>(*was); bool anew = false; if (m.changed({"choices"})) { anew = true, c.set_choices(o.choices); } if (m.changed({"chosen"}) || anew) { c.choose(o.chosen); } return was; } return select(m.in, std::move(o)).get(); }
static void fill_menu(Maker &m, MenuOptions &o) { F(label); F(id); F(icon); F(items); F(radial); F(variant); F(shows_label); F(disabled); F(hidden); F(learning); F(why_disabled); }
static Component *make_menu(Maker &m, Component *) { MenuOptions o; fill_menu(m, o); return menu(m.in, std::move(o)).get(); }
static void fill_radial(Maker &m, RadialOptions &o) { F(label); F(id); F(items); F(size); F(lets_through); F(on_pick); F(disabled); F(hidden); F(learning); F(why_disabled); }
static Component *make_radial(Maker &m, Component *was) { RadialOptions o; fill_radial(m, o); if (was) { auto &c = static_cast<Radial &>(*was); if (m.changed({"items"})) { c.set_items(o.items); } return was; } return radial(m.in, std::move(o)).get(); }
static void fill_accordion(Maker &m, AccordionOptions &o) { F(label); F(id); F(icon); F(text); F(open); F(alone); F(on_change); F(disabled); F(hidden); F(learning); F(why_disabled); }
static Component *make_accordion(Maker &m, Component *) { AccordionOptions o; fill_accordion(m, o); return accordion(m.in, std::move(o)).get(); }
static void fill_pager(Maker &m, PagerOptions &o) { F(label); F(id); F(page); F(count); F(width); F(on_change); F(disabled); F(hidden); F(learning); F(why_disabled); }
static Component *make_pager(Maker &m, Component *was) { PagerOptions o; fill_pager(m, o); if (was) { auto &c = static_cast<Pager &>(*was); if (m.changed({"page", "count"})) { c.set(o.page, o.count); } return was; } return pager(m.in, std::move(o)).get(); }
static void fill_bottom_bar(Maker &m, BottomBarOptions &o) { F(label); F(id); F(choices); F(chosen); F(width); F(on_change); F(disabled); F(hidden); F(learning); F(why_disabled); }
static Component *make_bottom_bar(Maker &m, Component *was) { BottomBarOptions o; fill_bottom_bar(m, o); if (was) { auto &c = static_cast<BottomBar &>(*was); bool anew = false; if (m.changed({"choices"})) { anew = true, c.set_choices(o.choices); } if (m.changed({"chosen"}) || anew) { c.choose(o.chosen); } return was; } return bottom_bar(m.in, std::move(o)).get(); }
static void fill_tree(Maker &m, TreeOptions &o) { F(label); F(id); F(nodes); F(open); F(chosen); F(width); F(on_change); F(on_open); F(changed); F(now); F(disabled); F(hidden); F(learning); F(why_disabled); }
static Component *make_tree(Maker &m, Component *was) { TreeOptions o; fill_tree(m, o); if (was) { auto &c = static_cast<Tree &>(*was); bool anew = false; if (m.changed({"nodes"})) { anew = true, c.set_nodes(o.nodes); } if (m.changed({"chosen"}) || anew) { c.choose(o.chosen); } return was; } return tree(m.in, std::move(o)).get(); }
static void fill_transfer_list(Maker &m, TransferListOptions &o) { F(label); F(id); F(items); F(chosen); F(available_label); F(chosen_label); F(most); F(width); F(on_change); F(changed); F(now); F(disabled); F(hidden); F(learning); F(why_disabled); }
static Component *make_transfer_list(Maker &m, Component *was) { TransferListOptions o; fill_transfer_list(m, o); if (was) { auto &c = static_cast<TransferList &>(*was); bool anew = false; if (m.changed({"items"})) { anew = true, c.set_items(o.items); } if (m.changed({"chosen"}) || anew) { c.set_chosen(o.chosen); } return was; } return transfer_list(m.in, std::move(o)).get(); }
static void fill_tag_field(Maker &m, TagFieldOptions &o) { F(label); F(id); F(tags); F(most); F(max_length); F(width); F(on_change); F(required); F(changed); F(now); F(disabled); F(hidden); F(learning); F(why_disabled); }
static Component *make_tag_field(Maker &m, Component *was) { TagFieldOptions o; fill_tag_field(m, o); if (was) { auto &c = static_cast<TagField &>(*was); if (m.changed({"tags"})) { c.set_tags(o.tags); } return was; } return tag_field(m.in, std::move(o)).get(); }
static void fill_combo_box(Maker &m, ComboBoxOptions &o) { F(label); F(id); F(choices); F(chosen); F(hint); F(width); F(on_change); F(changed); F(now); F(disabled); F(hidden); F(learning); F(why_disabled); }
static Component *make_combo_box(Maker &m, Component *was) { ComboBoxOptions o; fill_combo_box(m, o); if (was) { auto &c = static_cast<ComboBox &>(*was); bool anew = false; if (m.changed({"choices"})) { anew = true, c.set_choices(o.choices); } if (m.changed({"chosen"}) || anew) { c.choose(o.chosen); } return was; } return combo_box(m.in, std::move(o)).get(); }
static void fill_stepper(Maker &m, StepperOptions &o) { F(label); F(id); F(value); F(min); F(max); F(step); F(units); F(unit); F(width); F(on_change); F(must_reach); F(changed); F(now); F(disabled); F(hidden); F(learning); F(why_disabled); }
static Component *make_stepper(Maker &m, Component *was) { StepperOptions o; fill_stepper(m, o); if (was) { auto &c = static_cast<Stepper &>(*was); bool anew = false; if (m.changed({"unit"})) { anew = true, c.set_unit(o.unit); } if (m.changed({"must_reach"})) { anew = true, c.set_must_reach(o.must_reach); } if (m.changed({"value"}) || anew) { o.value ? c.set_value(*o.value) : c.set_unknown(); } return was; } return stepper(m.in, std::move(o)).get(); }
static void fill_pin_pad(Maker &m, PinPadOptions &o) { F(label); F(id); F(digits); F(tries); F(on_done); F(on_locked); F(disabled); F(hidden); F(learning); F(why_disabled); }
static Component *make_pin_pad(Maker &m, Component *) { PinPadOptions o; fill_pin_pad(m, o); return pin_pad(m.in, std::move(o)).get(); }
static void fill_pad(Maker &m, PadOptions &o) { F(label); F(id); F(x); F(y); F(min_x); F(max_x); F(min_y); F(max_y); F(step); F(unit); F(size); F(width); F(on_change); F(changed); F(now); F(disabled); F(hidden); F(learning); F(why_disabled); F(disabled_parts); F(part_names); }
static Component *make_pad(Maker &m, Component *was) { PadOptions o; fill_pad(m, o); if (was) { auto &c = static_cast<Pad &>(*was); if (m.changed({"x", "y"})) { c.set(o.x, o.y); } return was; } return pad(m.in, std::move(o)).get(); }
static void fill_reorder_list(Maker &m, ReorderListOptions &o) { F(label); F(id); F(items); F(width); F(on_change); F(changed); F(now); F(disabled); F(hidden); F(learning); F(why_disabled); }
static Component *make_reorder_list(Maker &m, Component *was) { ReorderListOptions o; fill_reorder_list(m, o); if (was) { auto &c = static_cast<ReorderList &>(*was); if (m.changed({"items"})) { c.set_items(o.items); } return was; } return reorder_list(m.in, std::move(o)).get(); }
static void fill_dialog(Maker &m, DialogOptions &o) { F(title); F(text); F(id); F(icon); F(tone); F(buttons); F(can_leave); F(on_closed); }
static Component *make_dialog(Maker &m, Component *) { DialogOptions o; fill_dialog(m, o); return dialog(m.stage, std::move(o)).get(); }
static void fill_sheet(Maker &m, SheetOptions &o) { F(title); F(id); F(height); F(centered); F(on_closed); }
static Component *make_sheet(Maker &m, Component *) { SheetOptions o; fill_sheet(m, o); return sheet(m.stage, std::move(o)).get(); }
static void fill_chooser(Maker &m, ChooserOptions &o) { F(id); F(owner); F(radial); F(on_closed); m.list_of(o); }
static Component *make_chooser(Maker &m, Component *) { ChooserOptions o; fill_chooser(m, o); return chooser(m.stage, std::move(o)).get(); }
static void fill_toast(Maker &m, ToastOptions &o) { F(text); F(id); F(icon); F(tone); F(action); F(on_action); F(ms); }
static Component *make_toast(Maker &m, Component *was) { ToastOptions o; fill_toast(m, o); if (was) { auto &c = static_cast<Toast &>(*was); c.set(std::move(o)); m.all_changed(); return was; } return toast(m.stage, std::move(o)).get(); }
static void fill_drawer(Maker &m, DrawerOptions &o) { F(title); F(id); F(choices); F(chosen); F(side); F(on_change); F(on_closed); }
static Component *make_drawer(Maker &m, Component *) { DrawerOptions o; fill_drawer(m, o); return drawer(m.stage, std::move(o)).get(); }
static void fill_keypad(Maker &m, KeypadOptions &o) { F(label); F(id); F(digits); F(secret); F(on_done); F(disabled); F(hidden); F(learning); F(why_disabled); }
static Component *make_keypad(Maker &m, Component *) { KeypadOptions o; fill_keypad(m, o); return keypad(m.in, std::move(o)).get(); }
static void fill_time_picker(Maker &m, TimeOptions &o) { F(label); F(id); F(hour); F(minute); F(step); F(twelve); F(second); F(on_change); F(on_time); F(changed); F(now); F(disabled); F(hidden); F(learning); F(why_disabled); F(disabled_parts); F(part_names); }
static Component *make_time_picker(Maker &m, Component *was) { TimeOptions o; fill_time_picker(m, o); if (was) { auto &c = static_cast<TimePicker &>(*was); if (m.changed({"hour", "minute"})) { c.set(o.hour, o.minute); } if (m.changed({"second"})) { c.set_second(o.second); } return was; } return time_picker(m.in, std::move(o)).get(); }
static void fill_color_picker(Maker &m, ColorOptions &o) { F(label); F(id); F(hue); F(light); F(size); F(on_change); F(saturation); F(alpha); F(layout); F(empty_middle); F(on_rgba); F(changed); F(now); F(disabled); F(hidden); F(learning); F(why_disabled); F(disabled_parts); F(part_names); }
static Component *make_color_picker(Maker &m, Component *was) { ColorOptions o; fill_color_picker(m, o); if (was) { auto &c = static_cast<ColorPicker &>(*was); if (m.changed({"hue", "light"})) { c.set(o.hue, o.light); } return was; } return color_picker(m.in, std::move(o)).get(); }
static void fill_calendar(Maker &m, CalendarOptions &o) { F(label); F(id); F(date); F(first_weekday); F(months); F(weekdays); F(on_change); F(on_done); F(changed); F(now); F(disabled); F(hidden); F(learning); F(why_disabled); m.marked(o); }
static Component *make_calendar(Maker &m, Component *was) { CalendarOptions o; fill_calendar(m, o); if (was) { auto &c = static_cast<Calendar &>(*was); if (m.changed({"date"})) { c.set(o.date); } return was; } return calendar(m.in, std::move(o)).get(); }
static void fill_date_field(Maker &m, DateFieldOptions &o) { F(label); F(id); F(value); F(order); F(first); F(last); F(today); F(allow_empty); F(week); F(first_weekday); F(width); F(on_change); F(on_done); F(required); F(changed); F(now); F(disabled); F(hidden); F(learning); F(why_disabled); }
static Component *make_date_field(Maker &m, Component *was) { DateFieldOptions o; fill_date_field(m, o); if (was) { auto &c = static_cast<DateField &>(*was); if (m.changed({"value"})) { m.hold(c, o.value); } return was; } return date_field(m.in, std::move(o)).get(); }
static void fill_date_range(Maker &m, DateRangeOptions &o) { F(label); F(id); F(value); F(order); F(first); F(last); F(today); F(allow_empty); F(width); F(on_change); F(required); F(changed); F(now); F(disabled); F(hidden); F(learning); F(why_disabled); }
static Component *make_date_range(Maker &m, Component *was) { DateRangeOptions o; fill_date_range(m, o); if (was) { auto &c = static_cast<DateRange &>(*was); if (m.changed({"value"})) { m.hold(c, o.value); } return was; } return date_range(m.in, std::move(o)).get(); }
static void fill_time_field(Maker &m, TimeFieldOptions &o) { F(label); F(id); F(value); F(allow_empty); F(step); F(first); F(last); F(twelve); F(width); F(on_change); F(on_done); F(required); F(changed); F(now); F(disabled); F(hidden); F(learning); F(why_disabled); }
static Component *make_time_field(Maker &m, Component *was) { TimeFieldOptions o; fill_time_field(m, o); if (was) { auto &c = static_cast<TimeField &>(*was); if (m.changed({"value"})) { m.hold(c, o.value); } return was; } return time_field(m.in, std::move(o)).get(); }
static void fill_duration_field(Maker &m, DurationFieldOptions &o) { F(label); F(id); F(value); F(allow_empty); F(days); F(seconds); F(min); F(max); F(width); F(on_change); F(on_done); F(required); F(changed); F(now); F(disabled); F(hidden); F(learning); F(why_disabled); }
static Component *make_duration_field(Maker &m, Component *was) { DurationFieldOptions o; fill_duration_field(m, o); if (was) { auto &c = static_cast<DurationField &>(*was); if (m.changed({"value"})) { m.hold(c, o.value); } return was; } return duration_field(m.in, std::move(o)).get(); }
static void fill_countdown(Maker &m, CountdownOptions &o) { F(label); F(length); F(elapsed); F(running); F(tone); F(size); F(on_done); m.clock(o); }
static Component *make_countdown(Maker &m, Component *was) { CountdownOptions o; fill_countdown(m, o); if (was) { auto &c = static_cast<Countdown &>(*was); if (m.changed({"length"})) { c.set_length(o.length); } return was; } return countdown(m.in, std::move(o)).get(); }
static void fill_stopwatch(Maker &m, StopwatchOptions &o) { F(label); F(elapsed); F(running); F(tenths); F(width); m.clock(o); }
static Component *make_stopwatch(Maker &m, Component *) { StopwatchOptions o; fill_stopwatch(m, o); return stopwatch(m.in, std::move(o)).get(); }
static void fill_clock(Maker &m, ClockFaceOptions &o) { F(label); F(time); F(digits); F(twelve); F(size); F(width); }
static Component *make_clock(Maker &m, Component *was) { ClockFaceOptions o; fill_clock(m, o); if (was) { auto &c = static_cast<ClockFace &>(*was); if (m.changed({"time"})) { c.set(o.time); } return was; } return clock(m.in, std::move(o)).get(); }
static void fill_weekdays(Maker &m, WeekdaysOptions &o) { F(label); F(id); F(days); F(first_weekday); F(width); F(on_change); F(changed); F(now); F(disabled); F(hidden); F(learning); F(why_disabled); F(disabled_parts); F(part_names); }
static Component *make_weekdays(Maker &m, Component *was) { WeekdaysOptions o; fill_weekdays(m, o); if (was) { auto &c = static_cast<Weekdays &>(*was); if (m.changed({"days"})) { c.set_days(o.days); } return was; } return weekdays(m.in, std::move(o)).get(); }
static void fill_date_picker(Maker &m, DatePickerOptions &o) { F(label); F(id); F(value); F(order); F(first); F(last); F(today); F(rows); F(width); F(on_change); F(on_done); F(changed); F(now); F(disabled); F(hidden); F(learning); F(why_disabled); }
static Component *make_date_picker(Maker &m, Component *was) { DatePickerOptions o; fill_date_picker(m, o); if (was) { auto &c = static_cast<DatePicker &>(*was); if (m.changed({"value"}) && !c.set_value(o.value)) { m.changes.emplace_back("value"); } return was; } return date_picker(m.in, std::move(o)).get(); }
static void fill_level(Maker &m, LevelOptions &o) { F(label); F(id); F(x); F(y); F(two_axes); F(within); F(range); F(step); F(size); F(width); F(on_zero); F(age); F(disabled); F(hidden); F(learning); F(why_disabled); }
static Component *make_level(Maker &m, Component *was) { LevelOptions o; fill_level(m, o); if (was) { auto &c = static_cast<Level &>(*was); if (m.changed({"x", "y"})) { c.set(o.x, o.y); } if (m.changed({"age"})) { c.set_age(o.age); } return was; } return level(m.in, std::move(o)).get(); }
static void fill_attitude(Maker &m, AttitudeOptions &o) { F(label); F(pitch); F(roll); F(step); F(size); F(width); F(age); }
static Component *make_attitude(Maker &m, Component *was) { AttitudeOptions o; fill_attitude(m, o); if (was) { auto &c = static_cast<Attitude &>(*was); if (m.changed({"pitch", "roll"})) { c.set(o.pitch, o.roll); } if (m.changed({"age"})) { c.set_age(o.age); } return was; } return attitude(m.in, std::move(o)).get(); }
static void fill_compass(Maker &m, CompassOptions &o) { F(label); F(id); F(heading); F(target); F(points); F(fixed); F(size); F(width); F(on_calibrate); F(age); F(disabled); F(hidden); F(learning); F(why_disabled); }
static Component *make_compass(Maker &m, Component *was) { CompassOptions o; fill_compass(m, o); if (was) { auto &c = static_cast<Compass &>(*was); if (m.changed({"heading"})) { c.set(o.heading); } if (m.changed({"target"})) { c.set_target(o.target); } if (m.changed({"age"})) { c.set_age(o.age); } return was; } return compass(m.in, std::move(o)).get(); }
static void fill_axes(Maker &m, AxesOptions &o) { F(label); F(id); F(kind); F(x); F(y); F(z); F(unit); F(range); F(step); F(magnitude); F(width); F(on_zero); F(age); F(disabled); F(hidden); F(learning); F(why_disabled); }
static Component *make_axes(Maker &m, Component *was) { AxesOptions o; fill_axes(m, o); if (was) { auto &c = static_cast<Axes &>(*was); if (m.changed({"x", "y", "z"})) { c.set(o.x, o.y, o.z); } if (m.changed({"age"})) { c.set_age(o.age); } return was; } return axes(m.in, std::move(o)).get(); }
static void fill_thermometer(Maker &m, ThermometerOptions &o) { F(label); F(value); F(unit); F(min); F(max); F(step); F(zones); F(feels); F(tone); F(width); F(age); }
static Component *make_thermometer(Maker &m, Component *was) { ThermometerOptions o; fill_thermometer(m, o); if (was) { auto &c = static_cast<Thermometer &>(*was); if (m.changed({"value", "feels"})) { c.set(o.value, o.feels); } if (m.changed({"age"})) { c.set_age(o.age); } return was; } return thermometer(m.in, std::move(o)).get(); }
static void fill_hygrometer(Maker &m, HygrometerOptions &o) { F(label); F(value); F(temperature); F(unit); F(zones); F(width); F(age); }
static Component *make_hygrometer(Maker &m, Component *was) { HygrometerOptions o; fill_hygrometer(m, o); if (was) { auto &c = static_cast<Hygrometer &>(*was); if (m.changed({"value", "temperature"})) { c.set(o.value, o.temperature); } if (m.changed({"age"})) { c.set_age(o.age); } return was; } return hygrometer(m.in, std::move(o)).get(); }
static void fill_barometer(Maker &m, BarometerOptions &o) { F(label); F(value); F(unit); F(min); F(max); F(step); F(samples); F(trends); F(size); F(width); F(age); }
static Component *make_barometer(Maker &m, Component *was) { BarometerOptions o; fill_barometer(m, o); if (was) { auto &c = static_cast<Barometer &>(*was); bool anew = false; if (m.changed({"samples"})) { anew = true, c.set_samples(o.samples); } if (m.changed({"age"})) { anew = true, c.set_age(o.age); } if (m.changed({"value"}) || anew) { c.set(o.value); } return was; } return barometer(m.in, std::move(o)).get(); }
static void fill_altimeter(Maker &m, AltimeterOptions &o) { F(label); F(id); F(pressure); F(reference); F(unit); F(reference_unit); F(step); F(width); F(on_reference); F(age); F(disabled); F(hidden); F(learning); F(why_disabled); }
static Component *make_altimeter(Maker &m, Component *was) { AltimeterOptions o; fill_altimeter(m, o); if (was) { auto &c = static_cast<Altimeter &>(*was); if (m.changed({"pressure"})) { c.set(o.pressure); } if (m.changed({"reference"})) { c.set_reference(o.reference); } if (m.changed({"age"})) { c.set_age(o.age); } return was; } return altimeter(m.in, std::move(o)).get(); }
static void fill_air_quality(Maker &m, AirQualityOptions &o) { F(kind); F(label); F(id); F(value); F(zones); F(min); F(max); F(width); F(on_calibrate); F(age); F(disabled); F(hidden); F(learning); F(why_disabled); }
static Component *make_air_quality(Maker &m, Component *was) { AirQualityOptions o; fill_air_quality(m, o); if (was) { auto &c = static_cast<AirQuality &>(*was); bool anew = false; if (m.changed({"age"})) { anew = true, c.set_age(o.age); } if (m.changed({"value"}) || anew) { c.set(o.value); } return was; } return air_quality(m.in, std::move(o)).get(); }
static void fill_light_level(Maker &m, LightLevelOptions &o) { F(kind); F(label); F(value); F(zones); F(width); F(age); }
static Component *make_light_level(Maker &m, Component *was) { LightLevelOptions o; fill_light_level(m, o); if (was) { auto &c = static_cast<LightLevel &>(*was); bool anew = false; if (m.changed({"age"})) { anew = true, c.set_age(o.age); } if (m.changed({"value"}) || anew) { c.set(o.value); } return was; } return light_level(m.in, std::move(o)).get(); }
static void fill_wind(Maker &m, WindOptions &o) { F(label); F(speed); F(from); F(gust); F(unit); F(zones); F(points); F(size); F(width); F(age); }
static Component *make_wind(Maker &m, Component *was) { WindOptions o; fill_wind(m, o); if (was) { auto &c = static_cast<Wind &>(*was); if (m.changed({"speed", "from", "gust"})) { c.set(o.speed, o.from, o.gust); } if (m.changed({"age"})) { c.set_age(o.age); } return was; } return wind(m.in, std::move(o)).get(); }
static void fill_battery(Maker &m, BatteryOptions &o) { F(label); F(level); F(charging); F(left); F(zones); F(width); F(age); }
static Component *make_battery(Maker &m, Component *was) { BatteryOptions o; fill_battery(m, o); if (was) { auto &c = static_cast<Battery &>(*was); if (m.changed({"level", "charging", "left"})) { c.set(o.level, o.charging, o.left); } if (m.changed({"age"})) { c.set_age(o.age); } return was; } return battery(m.in, std::move(o)).get(); }
static void fill_power_meter(Maker &m, PowerMeterOptions &o) { F(label); F(id); F(shows); F(voltage); F(current); F(power); F(energy); F(unit); F(block); F(width); F(on_reset); F(age); F(disabled); F(hidden); F(learning); F(why_disabled); }
static Component *make_power_meter(Maker &m, Component *was) { PowerMeterOptions o; fill_power_meter(m, o); if (was) { auto &c = static_cast<PowerMeter &>(*was); if (m.changed({"voltage", "current", "power", "energy"})) { c.set(o.voltage, o.current, o.power, o.energy); } if (m.changed({"age"})) { c.set_age(o.age); } return was; } return power_meter(m.in, std::move(o)).get(); }
static void fill_position(Maker &m, PositionOptions &o) { F(label); F(fix); F(satellites); F(latitude); F(longitude); F(form); F(altitude); F(altitude_unit); F(speed); F(speed_unit); F(course); F(width); F(age); }
static Component *make_position(Maker &m, Component *was) { PositionOptions o; fill_position(m, o); if (was) { auto &c = static_cast<Position &>(*was); if (m.changed({"fix", "latitude", "longitude"})) { c.set(o.fix, o.latitude, o.longitude); } if (m.changed({"satellites"})) { c.set_satellites(o.satellites); } if (m.changed({"speed", "course", "altitude"})) { c.set_moving(o.speed, o.course, o.altitude); } if (m.changed({"age"})) { c.set_age(o.age); } return was; } return position(m.in, std::move(o)).get(); }
static void fill_distance(Maker &m, DistanceOptions &o) { F(label); F(value); F(min); F(max); F(near_at); F(unit); F(step); F(width); F(age); }
static Component *make_distance(Maker &m, Component *was) { DistanceOptions o; fill_distance(m, o); if (was) { auto &c = static_cast<Distance &>(*was); bool anew = false; if (m.changed({"age"})) { anew = true, c.set_age(o.age); } if (m.changed({"value"}) || anew) { c.set(o.value); } return was; } return distance(m.in, std::move(o)).get(); }
static void fill_presence(Maker &m, PresenceOptions &o) { F(label); F(there); F(since); F(width); F(age); }
static Component *make_presence(Maker &m, Component *was) { PresenceOptions o; fill_presence(m, o); if (was) { auto &c = static_cast<Presence &>(*was); if (m.changed({"there", "since"})) { c.set(o.there, o.since); } if (m.changed({"age"})) { c.set_age(o.age); } return was; } return presence(m.in, std::move(o)).get(); }
static void fill_tank(Maker &m, TankOptions &o) { F(label); F(level); F(capacity); F(unit); F(zones); F(marks); F(tone); F(height); F(width); F(age); }
static Component *make_tank(Maker &m, Component *was) { TankOptions o; fill_tank(m, o); if (was) { auto &c = static_cast<Tank &>(*was); if (m.changed({"level"})) { c.set(o.level); } if (m.changed({"age"})) { c.set_age(o.age); } return was; } return tank(m.in, std::move(o)).get(); }
static void fill_scale(Maker &m, ScaleOptions &o) { F(label); F(id); F(weight); F(stable); F(tare); F(capacity); F(unit); F(step); F(width); F(on_tare); F(age); F(disabled); F(hidden); F(learning); F(why_disabled); }
static Component *make_scale(Maker &m, Component *was) { ScaleOptions o; fill_scale(m, o); if (was) { auto &c = static_cast<Scale &>(*was); if (m.changed({"weight", "stable"})) { c.set(o.weight, o.stable); } if (m.changed({"tare"})) { c.set_tare(o.tare); } if (m.changed({"age"})) { c.set_age(o.age); } return was; } return scale(m.in, std::move(o)).get(); }
static void fill_pulse(Maker &m, PulseOptions &o) { F(label); F(worn); F(rate); F(oxygen); F(with_oxygen); F(zones); F(width); F(age); }
static Component *make_pulse(Maker &m, Component *was) { PulseOptions o; fill_pulse(m, o); if (was) { auto &c = static_cast<Pulse &>(*was); if (m.changed({"worn", "rate", "oxygen"})) { c.set_worn(o.worn), c.set(o.rate, o.oxygen); } if (m.changed({"age"})) { c.set_age(o.age); } return was; } return pulse(m.in, std::move(o)).get(); }
static void fill_ipv4_field(Maker &m, Ipv4Options &o) { F(label); F(id); F(value); F(allow_empty); F(kind); F(prefix); F(width); F(on_change); F(on_done); F(required); F(changed); F(now); F(disabled); F(hidden); F(learning); F(why_disabled); }
static Component *make_ipv4_field(Maker &m, Component *was) { Ipv4Options o; fill_ipv4_field(m, o); if (was) { auto &c = static_cast<Ipv4Field &>(*was); if (m.changed({"value"})) { m.hold(c, o.value); } return was; } return ipv4_field(m.in, std::move(o)).get(); }
static void fill_ipv6_field(Maker &m, Ipv6Options &o) { F(label); F(id); F(value); F(allow_empty); F(by_digit); F(width); F(on_change); F(on_done); F(required); F(changed); F(now); F(disabled); F(hidden); F(learning); F(why_disabled); }
static Component *make_ipv6_field(Maker &m, Component *was) { Ipv6Options o; fill_ipv6_field(m, o); if (was) { auto &c = static_cast<Ipv6Field &>(*was); if (m.changed({"value"})) { m.hold(c, o.value); } return was; } return ipv6_field(m.in, std::move(o)).get(); }
static void fill_prefix_field(Maker &m, PrefixOptions &o) { F(label); F(id); F(family); F(value); F(allow_empty); F(width); F(on_change); F(required); F(changed); F(now); F(disabled); F(hidden); F(learning); F(why_disabled); }
static Component *make_prefix_field(Maker &m, Component *was) { PrefixOptions o; fill_prefix_field(m, o); if (was) { auto &c = static_cast<PrefixField &>(*was); if (m.changed({"value"})) { m.hold(c, o.value); } return was; } return prefix_field(m.in, std::move(o)).get(); }
static void fill_mask_field(Maker &m, MaskOptions &o) { F(label); F(id); F(value); F(allow_empty); F(width); F(on_change); F(required); F(changed); F(now); F(disabled); F(hidden); F(learning); F(why_disabled); }
static Component *make_mask_field(Maker &m, Component *was) { MaskOptions o; fill_mask_field(m, o); if (was) { auto &c = static_cast<MaskField &>(*was); if (m.changed({"value"})) { m.hold(c, o.value); } return was; } return mask_field(m.in, std::move(o)).get(); }
static void fill_cidr_field(Maker &m, CidrOptions &o) { F(label); F(id); F(value); F(allow_empty); F(by_digit); F(width); F(on_change); F(on_done); F(required); F(changed); F(now); F(disabled); F(hidden); F(learning); F(why_disabled); }
static Component *make_cidr_field(Maker &m, Component *was) { CidrOptions o; fill_cidr_field(m, o); if (was) { auto &c = static_cast<CidrField &>(*was); if (m.changed({"value"})) { m.hold(c, o.value); } return was; } return cidr_field(m.in, std::move(o)).get(); }
static void fill_port_field(Maker &m, PortOptions &o) { F(label); F(id); F(value); F(allow_empty); F(allow_zero); F(names); F(width); F(on_change); F(on_done); F(required); F(changed); F(now); F(disabled); F(hidden); F(learning); F(why_disabled); }
static Component *make_port_field(Maker &m, Component *was) { PortOptions o; fill_port_field(m, o); if (was) { auto &c = static_cast<PortField &>(*was); if (m.changed({"value"})) { m.hold(c, o.value); } return was; } return port_field(m.in, std::move(o)).get(); }
static void fill_mac_field(Maker &m, MacOptions &o) { F(label); F(id); F(value); F(allow_empty); F(separator); F(width); F(on_change); F(on_done); F(required); F(changed); F(now); F(disabled); F(hidden); F(learning); F(why_disabled); }
static Component *make_mac_field(Maker &m, Component *was) { MacOptions o; fill_mac_field(m, o); if (was) { auto &c = static_cast<MacField &>(*was); if (m.changed({"value"})) { m.hold(c, o.value); } return was; } return mac_field(m.in, std::move(o)).get(); }
static void fill_host_field(Maker &m, HostOptions &o) { F(label); F(id); F(value); F(allow_empty); F(width); F(on_change); F(on_done); F(required); F(changed); F(now); F(disabled); F(hidden); F(learning); F(why_disabled); }
static Component *make_host_field(Maker &m, Component *was) { HostOptions o; fill_host_field(m, o); if (was) { auto &c = static_cast<HostField &>(*was); if (m.changed({"value"})) { m.hold(c, o.value); } return was; } return host_field(m.in, std::move(o)).get(); }
static void fill_signal(Maker &m, SignalOptions &o) { F(dbm); F(share); F(size); F(label); F(known); F(shows_dbm); F(none_at); F(best_at); }
static Component *make_signal(Maker &m, Component *was) { SignalOptions o; fill_signal(m, o); if (was) { auto &c = static_cast<Signal &>(*was); if (m.changed({"dbm", "share", "known"})) { o.dbm ? c.set_dbm(o.dbm) : c.set_share(o.share); c.set_known(o.known && (o.dbm || std::isfinite(o.share))); } return was; } return signal(m.in, std::move(o)).get(); }
static void fill_network_row(Maker &m, NetworkRowOptions &o) { F(name); F(id); F(dbm); F(share); F(secured); F(in_use); F(on_press); F(disabled); F(hidden); F(learning); F(why_disabled); }
static Component *make_network_row(Maker &m, Component *was) { NetworkRowOptions o; fill_network_row(m, o); if (was) { auto &c = static_cast<NetworkRow &>(*was); if (m.changed({"dbm", "share"})) { o.dbm ? c.set_dbm(o.dbm) : c.set_share(o.share); } if (m.changed({"in_use"})) { c.set_in_use(o.in_use); } return was; } return network_row(m.in, std::move(o)).get(); }
static void fill_color_field(Maker &m, ColorFieldOptions &o) { F(label); F(id); F(value); F(allow_empty); F(alpha); F(width); F(on_change); F(on_done); F(required); F(changed); F(now); F(disabled); F(hidden); F(learning); F(why_disabled); }
static Component *make_color_field(Maker &m, Component *was) { ColorFieldOptions o; fill_color_field(m, o); if (was) { auto &c = static_cast<ColorField &>(*was); if (m.changed({"value"})) { m.hold(c, o.value); } return was; } return color_field(m.in, std::move(o)).get(); }
static void fill_alpha_slider(Maker &m, AlphaSliderOptions &o) { F(label); F(id); F(color); F(value); F(width); F(on_change); F(changed); F(now); F(disabled); F(hidden); F(learning); F(why_disabled); }
static Component *make_alpha_slider(Maker &m, Component *was) { AlphaSliderOptions o; fill_alpha_slider(m, o); if (was) { auto &c = static_cast<AlphaSlider &>(*was); bool anew = false; if (m.changed({"color"})) { anew = true, c.set_color(o.color); } if (m.changed({"value"}) || anew) { c.set_value(o.value); } return was; } return alpha_slider(m.in, std::move(o)).get(); }
static void fill_channels(Maker &m, ChannelsOptions &o) { F(label); F(id); F(value); F(space); F(alpha); F(step); F(width); F(on_change); F(changed); F(now); F(disabled); F(hidden); F(learning); F(why_disabled); F(disabled_parts); F(part_names); }
static Component *make_channels(Maker &m, Component *was) { ChannelsOptions o; fill_channels(m, o); if (was) { auto &c = static_cast<Channels &>(*was); if (m.changed({"value"}) && !c.set_value(o.value)) { m.changes.emplace_back("value"); } return was; } return channels(m.in, std::move(o)).get(); }
static void fill_swatches(Maker &m, SwatchesOptions &o) { F(label); F(id); F(colors); F(value); F(remember); F(width); F(on_change); F(changed); F(now); F(disabled); F(hidden); F(learning); F(why_disabled); }
static Component *make_swatches(Maker &m, Component *was) { SwatchesOptions o; fill_swatches(m, o); if (was) { auto &c = static_cast<Swatches &>(*was); bool anew = false; if (m.changed({"colors"})) { anew = true, c.set_colors(o.colors); } if (m.changed({"value"}) || anew) { c.choose(o.value); } return was; } return swatches(m.in, std::move(o)).get(); }
static void fill_color_well(Maker &m, ColorWellOptions &o) { F(label); F(id); F(value); F(alpha); F(layout); F(width); F(on_change); F(on_done); F(changed); F(now); F(disabled); F(hidden); F(learning); F(why_disabled); }
static Component *make_color_well(Maker &m, Component *was) { ColorWellOptions o; fill_color_well(m, o); if (was) { auto &c = static_cast<ColorWell &>(*was); if (m.changed({"value"}) && !c.set_value(o.value)) { m.changes.emplace_back("value"); } return was; } return color_well(m.in, std::move(o)).get(); }
static void fill_gradient_field(Maker &m, GradientFieldOptions &o) { F(label); F(id); F(value); F(alpha); F(layout); F(width); F(on_change); F(required); F(changed); F(now); F(disabled); F(hidden); F(learning); F(why_disabled); }
static Component *make_gradient_field(Maker &m, Component *was) { GradientFieldOptions o; fill_gradient_field(m, o); if (was) { auto &c = static_cast<GradientField &>(*was); if (m.changed({"value"})) { m.hold(c, o.value); } return was; } return gradient_field(m.in, std::move(o)).get(); }
static void fill_keyboard(Maker &m, KeyboardOptions &o) { F(label); F(id); F(layout); F(page); F(secret); F(width); F(on_key); F(on_done); F(disabled); F(hidden); F(learning); F(why_disabled); }
static Component *make_keyboard(Maker &m, Component *) { KeyboardOptions o; fill_keyboard(m, o); return keyboard(m.in, std::move(o)).get(); }
static void fill_text_field(Maker &m, TextFieldOptions &o) { F(label); F(id); F(value); F(allow_empty); F(placeholder); F(max_length); F(kind); F(width); F(on_change); F(on_done); F(required); F(changed); F(now); F(disabled); F(hidden); F(learning); F(why_disabled); m.validate(o); }
static Component *make_text_field(Maker &m, Component *was) { TextFieldOptions o; fill_text_field(m, o); if (was) { auto &c = static_cast<TextField &>(*was); if (m.changed({"value"})) { m.hold(c, o.value); } return was; } return text_field(m.in, std::move(o)).get(); }
static void fill_secret_field(Maker &m, SecretFieldOptions &o) { F(label); F(id); F(value); F(allow_empty); F(placeholder); F(max_length); F(kind); F(width); F(on_change); F(on_done); F(required); F(changed); F(now); F(disabled); F(hidden); F(learning); F(why_disabled); m.validate(o); }
static Component *make_secret_field(Maker &m, Component *was) { SecretFieldOptions o; fill_secret_field(m, o); if (was) { auto &c = static_cast<SecretField &>(*was); if (m.changed({"value"})) { m.hold(c, o.value); } return was; } return secret_field(m.in, std::move(o)).get(); }
static void fill_unseen_field(Maker &m, UnseenFieldOptions &o) { F(label); F(id); F(entered); F(mark); F(value); F(allow_empty); F(placeholder); F(max_length); F(kind); F(width); F(on_change); F(on_done); F(required); F(changed); F(now); F(disabled); F(hidden); F(learning); F(why_disabled); m.validate(o); }
static Component *make_unseen_field(Maker &m, Component *was) { UnseenFieldOptions o; fill_unseen_field(m, o); if (was) { auto &c = static_cast<UnseenField &>(*was); bool anew = false; if (m.changed({"entered"})) { anew = true, c.set_entered(o.entered); } if (m.changed({"mark"})) { anew = true, c.set_mark(o.mark); } if (m.changed({"value"}) || anew) { m.hold(c, o.value); } return was; } return unseen_field(m.in, std::move(o)).get(); }
static void fill_search_field(Maker &m, SearchFieldOptions &o) { F(label); F(id); F(value); F(allow_empty); F(placeholder); F(max_length); F(width); F(on_change); F(on_done); F(required); F(changed); F(now); F(disabled); F(hidden); F(learning); F(why_disabled); m.list_of(o); }
static Component *make_search_field(Maker &m, Component *was) { SearchFieldOptions o; fill_search_field(m, o); if (was) { auto &c = static_cast<SearchField &>(*was); if (m.changed({"value"})) { m.hold(c, o.value); } return was; } return search_field(m.in, std::move(o)).get(); }
static void fill_code_field(Maker &m, CodeFieldOptions &o) { F(label); F(id); F(value); F(allow_empty); F(digits); F(letters); F(width); F(on_change); F(on_done); F(required); F(changed); F(now); F(disabled); F(hidden); F(learning); F(why_disabled); }
static Component *make_code_field(Maker &m, Component *was) { CodeFieldOptions o; fill_code_field(m, o); if (was) { auto &c = static_cast<CodeField &>(*was); if (m.changed({"value"})) { m.hold(c, o.value); } return was; } return code_field(m.in, std::move(o)).get(); }
static void fill_hex_field(Maker &m, HexFieldOptions &o) { F(label); F(id); F(bytes); F(value); F(allow_empty); F(separator); F(group); F(by_digit); F(width); F(on_change); F(required); F(changed); F(now); F(disabled); F(hidden); F(learning); F(why_disabled); }
static Component *make_hex_field(Maker &m, Component *was) { HexFieldOptions o; fill_hex_field(m, o); if (was) { auto &c = static_cast<HexField &>(*was); if (m.changed({"value"})) { m.hold(c, o.value); } return was; } return hex_field(m.in, std::move(o)).get(); }
static void fill_hold_to_confirm(Maker &m, HoldToConfirmOptions &o) { F(label); F(id); F(icon); F(tone); F(ms); F(width); F(on_confirm); F(disabled); F(hidden); F(learning); F(why_disabled); }
static Component *make_hold_to_confirm(Maker &m, Component *) { HoldToConfirmOptions o; fill_hold_to_confirm(m, o); return hold_to_confirm(m.in, std::move(o)).get(); }
static void fill_slide_to_confirm(Maker &m, SlideToConfirmOptions &o) { F(label); F(id); F(icon); F(tone); F(width); F(on_confirm); F(disabled); F(hidden); F(learning); F(why_disabled); }
static Component *make_slide_to_confirm(Maker &m, Component *) { SlideToConfirmOptions o; fill_slide_to_confirm(m, o); return slide_to_confirm(m.in, std::move(o)).get(); }
static void fill_read_first(Maker &m, ReadFirstOptions &o) { F(title); F(text); F(id); F(button); F(tone); F(height); F(width); F(on_confirm); F(disabled); F(hidden); F(learning); F(why_disabled); }
static Component *make_read_first(Maker &m, Component *was) { ReadFirstOptions o; fill_read_first(m, o); if (was) { auto &c = static_cast<ReadFirst &>(*was); if (m.changed({"title", "text"})) { c.set_text(o.title, o.text); } return was; } return read_first(m.in, std::move(o)).get(); }
static void fill_envelope(Maker &m, EnvelopeOptions &o) { F(label); F(id); F(stages); F(shortest); F(longest); F(steps); F(marks); F(curves); F(tone); F(width); F(height); F(on_change); F(changed); F(now); F(disabled); F(hidden); F(learning); F(why_disabled); F(disabled_parts); F(part_names); }
static Component *make_envelope(Maker &m, Component *was) { EnvelopeOptions o; fill_envelope(m, o); if (was) { auto &c = static_cast<Envelope &>(*was); if (m.changed({"stages"})) { c.set_stages(o.stages); } return was; } return envelope(m.in, std::move(o)).get(); }
static void fill_waveform(Maker &m, WaveformOptions &o) { F(label); F(id); F(samples); F(shape); F(turns); F(length); F(step); F(unit); F(start); F(end); F(loop_from); F(loop_to); F(playhead); F(zoom); F(view); F(tone); F(width); F(height); F(on_change); F(changed); F(now); F(disabled); F(hidden); F(learning); F(why_disabled); }
static Component *make_waveform(Maker &m, Component *was) { WaveformOptions o; fill_waveform(m, o); if (was) { auto &c = static_cast<Waveform &>(*was); if (m.changed({"samples"})) { c.set_samples(o.samples); } if (m.changed({"shape"})) { c.set_shape(o.shape); } if (m.changed({"playhead"})) { c.set_playhead(o.playhead); } if (m.changed({"zoom", "view"})) { c.set_view(o.zoom, o.view); } return was; } return waveform(m.in, std::move(o)).get(); }
static void fill_scope(Maker &m, ScopeOptions &o) { F(label); F(samples); F(min); F(max); F(trigger); F(step); F(unit); F(tone); F(width); F(height); }
static Component *make_scope(Maker &m, Component *was) { ScopeOptions o; fill_scope(m, o); if (was) { auto &c = static_cast<Scope &>(*was); if (m.changed({"samples"})) { c.set(o.samples); } return was; } return scope(m.in, std::move(o)).get(); }
static void fill_spectrum(Maker &m, SpectrumOptions &o) { F(label); F(levels); F(peaks); F(low); F(high); F(even); F(min); F(max); F(step); F(tone); F(width); F(height); }
static Component *make_spectrum(Maker &m, Component *was) { SpectrumOptions o; fill_spectrum(m, o); if (was) { auto &c = static_cast<Spectrum &>(*was); if (m.changed({"levels", "peaks"})) { c.set(o.levels, o.peaks); } return was; } return spectrum(m.in, std::move(o)).get(); }
static void fill_keys(Maker &m, KeysOptions &o) { F(label); F(id); F(from); F(to); F(octave); F(least_octave); F(most_octave); F(velocity); F(by_place); F(held); F(highlight); F(names); F(middle_c); F(flats); F(width); F(height); F(on_note); F(on_octave); F(disabled); F(hidden); F(learning); F(why_disabled); }
static Component *make_keys(Maker &m, Component *was) { KeysOptions o; fill_keys(m, o); if (was) { auto &c = static_cast<Keys &>(*was); if (m.changed({"held"})) { c.set_held(o.held); } if (m.changed({"highlight"})) { c.set_highlight(o.highlight); } return was; } return keys(m.in, std::move(o)).get(); }
static void fill_step_sequencer(Maker &m, StepSequencerOptions &o) { F(label); F(id); F(rows); F(steps); F(length); F(group); F(on); F(amounts); F(playhead); F(tone); F(gap); F(row_gap); F(width); F(on_change); F(on_amount); F(on_length); F(changed); F(now); F(disabled); F(hidden); F(learning); F(why_disabled); }
static Component *make_step_sequencer(Maker &m, Component *was) { StepSequencerOptions o; fill_step_sequencer(m, o); if (was) { auto &c = static_cast<StepSequencer &>(*was); if (m.changed({"on"})) { c.set_on(o.on); } if (m.changed({"playhead"})) { c.set_playhead(o.playhead); } if (m.changed({"length"})) { c.set_length(o.length); } return was; } return step_sequencer(m.in, std::move(o)).get(); }
static void fill_piano_roll(Maker &m, PianoRollOptions &o) { F(label); F(id); F(notes); F(from); F(to); F(length); F(bar); F(snap); F(highlight); F(playhead); F(loop_from); F(loop_to); F(zoom); F(view); F(zoom_notes); F(view_notes); F(selected); F(velocities); F(tools); F(middle_c); F(flats); F(tone); F(width); F(height); F(on_change); F(on_edit); F(on_select); F(on_view); F(changed); F(now); F(disabled); F(hidden); F(learning); F(why_disabled); }
static Component *make_piano_roll(Maker &m, Component *was) { PianoRollOptions o; fill_piano_roll(m, o); if (was) { auto &c = static_cast<PianoRoll &>(*was); bool anew = false; if (m.changed({"notes"})) { anew = true, c.set_notes(o.notes); } if (m.changed({"playhead"})) { anew = true, c.set_playhead(o.playhead); } if (m.changed({"snap"})) { anew = true, c.set_snap(o.snap); } if (m.changed({"zoom", "view", "zoom_notes", "view_notes"})) { anew = true, c.set_view(o.zoom, o.view, o.zoom_notes, o.view_notes); } if (m.changed({"selected"}) || anew) { c.select(o.selected); } return was; } return piano_roll(m.in, std::move(o)).get(); }
static void fill_clip_grid(Maker &m, ClipGridOptions &o) { F(label); F(id); F(tracks); F(scenes); F(clips); F(can_record); F(tone); F(width); F(on_clip); F(on_scene); F(on_stop); F(disabled); F(hidden); F(learning); F(why_disabled); }
static Component *make_clip_grid(Maker &m, Component *was) { ClipGridOptions o; fill_clip_grid(m, o); if (was) { auto &c = static_cast<ClipGrid &>(*was); bool anew = false; if (m.changed({"tracks", "scenes"})) { anew = true, c.set_names(o.tracks, o.scenes); } if (m.changed({"clips"}) || anew) { c.set_clips(o.clips); } return was; } return clip_grid(m.in, std::move(o)).get(); }
static void fill_scale_chooser(Maker &m, ScaleChooserOptions &o) { F(label); F(id); F(root); F(mode); F(modes); F(flats); F(rows); F(width); F(on_change); F(changed); F(now); F(disabled); F(hidden); F(learning); F(why_disabled); }
static Component *make_scale_chooser(Maker &m, Component *was) { ScaleChooserOptions o; fill_scale_chooser(m, o); if (was) { auto &c = static_cast<ScaleChooser &>(*was); if (m.changed({"root", "mode"}) && !c.set(o.root, o.mode)) { m.changes.emplace_back("root"); } return was; } return scale_chooser(m.in, std::move(o)).get(); }
static void fill_note_lanes(Maker &m, NoteLanesOptions &o) { F(label); F(notes); F(from); F(to); F(octave); F(time); F(shows); F(bar); F(middle_c); F(flats); F(tone); F(left_tone); F(width); F(height); }
static Component *make_note_lanes(Maker &m, Component *was) { NoteLanesOptions o; fill_note_lanes(m, o); if (was) { auto &c = static_cast<NoteLanes &>(*was); if (m.changed({"notes"})) { c.set_notes(o.notes); } if (m.changed({"time"})) { c.set_time(o.time); } if (m.changed({"octave"})) { c.set_octave(o.octave); } return was; } return note_lanes(m.in, std::move(o)).get(); }
static void fill_mpe_keys(Maker &m, MpeKeysOptions &o) { F(label); F(id); F(from); F(to); F(octave); F(least_octave); F(most_octave); F(bend_range); F(relative_slide); F(members); F(upper); F(velocity); F(held); F(highlight); F(names); F(middle_c); F(flats); F(width); F(height); F(on_start); F(on_move); F(on_end); F(on_octave); F(disabled); F(hidden); F(learning); F(why_disabled); }
static Component *make_mpe_keys(Maker &m, Component *was) { MpeKeysOptions o; fill_mpe_keys(m, o); if (was) { auto &c = static_cast<MpeKeys &>(*was); if (m.changed({"held"})) { c.set_held(o.held); } if (m.changed({"highlight"})) { c.set_highlight(o.highlight); } return was; } return mpe_keys(m.in, std::move(o)).get(); }
static void fill_xy_field(Maker &m, XyFieldOptions &o) { F(label); F(id); F(targets); F(x); F(y); F(can_choose); F(sprung); F(size); F(tone); F(width); F(on_change); F(on_choose); F(changed); F(now); F(disabled); F(hidden); F(learning); F(why_disabled); F(disabled_parts); F(part_names); }
static Component *make_xy_field(Maker &m, Component *was) { XyFieldOptions o; fill_xy_field(m, o); if (was) { auto &c = static_cast<XyField &>(*was); if (m.changed({"targets", "x", "y"})) { c.set_targets(o.targets, o.x, o.y); } return was; } return xy_field(m.in, std::move(o)).get(); }
static void fill_xyz_surface(Maker &m, XyzSurfaceOptions &o) { F(label); F(id); F(mode); F(modes); F(pads); F(columns); F(rows); F(faders); F(middle_c); F(flats); F(tone); F(width); F(height); F(on_start); F(on_move); F(on_end); F(on_fader); F(on_mode); F(disabled); F(hidden); F(learning); F(why_disabled); }
static Component *make_xyz_surface(Maker &m, Component *was) { XyzSurfaceOptions o; fill_xyz_surface(m, o); if (was) { auto &c = static_cast<XyzSurface &>(*was); if (m.changed({"mode"})) { c.set_mode(o.mode); } if (m.changed({"pads"})) { c.set_pads(o.pads); } return was; } return xyz_surface(m.in, std::move(o)).get(); }
static void fill_mixer_strip(Maker &m, MixerStripOptions &o) { F(label); F(id); F(level); F(takes_hold); F(must_reach); F(min); F(max); F(level_unit); F(level_steps); F(pan); F(pan_min); F(pan_max); F(pan_step); F(pan_middle); F(mute); F(solo); F(arm); F(left); F(right); F(peak_left); F(peak_right); F(clip_left); F(clip_right); F(tone); F(length); F(on_level); F(on_pan); F(on_mute); F(on_solo); F(on_arm); F(level_says); F(pan_says); F(disabled); F(hidden); F(learning); F(why_disabled); F(disabled_parts); F(part_names); }
static Component *make_mixer_strip(Maker &m, Component *was) { MixerStripOptions o; fill_mixer_strip(m, o); if (was) { auto &c = static_cast<MixerStrip &>(*was); bool anew = false; if (m.changed({"pan"})) { anew = true, c.set_pan(o.pan); } if (m.changed({"mute"})) { anew = true, c.set_mute(o.mute); } if (m.changed({"solo"})) { anew = true, c.set_solo(o.solo); } if (m.changed({"arm"})) { anew = true, c.set_arm(o.arm); } if (m.changed({"takes_hold"})) { anew = true, c.set_takes_hold(o.takes_hold); } if (m.changed({"must_reach"})) { anew = true, c.set_must_reach(o.must_reach); } if (m.changed({"level_says"})) { anew = true, c.set_level_says(o.level_says); } if (m.changed({"pan_says"})) { anew = true, c.set_pan_says(o.pan_says); } if (m.changed({"level"}) || anew) { o.level ? c.set_level(*o.level) : c.set_unknown(); } return was; } return mixer_strip(m.in, std::move(o)).get(); }
static void fill_stereo_meter(Maker &m, StereoMeterOptions &o) { F(label); F(id); F(left); F(right); F(peak_left); F(peak_right); F(clip_left); F(clip_right); F(min); F(max); F(step); F(unit); F(scale); F(bands); F(hangs); F(tone); F(upright); F(ruler); F(correlation); F(length); F(width); F(on_clear); F(disabled); F(hidden); F(learning); F(why_disabled); }
static Component *make_stereo_meter(Maker &m, Component *was) { StereoMeterOptions o; fill_stereo_meter(m, o); if (was) { auto &c = static_cast<StereoMeter &>(*was); if (m.changed({"correlation"})) { c.set_correlation(o.correlation); } return was; } return stereo_meter(m.in, std::move(o)).get(); }
static void fill_note_field(Maker &m, NoteFieldOptions &o) { F(label); F(id); F(value); F(allow_empty); F(min); F(max); F(middle_c); F(flats); F(width); F(on_change); F(required); F(changed); F(now); F(disabled); F(hidden); F(learning); F(why_disabled); }
static Component *make_note_field(Maker &m, Component *was) { NoteFieldOptions o; fill_note_field(m, o); if (was) { auto &c = static_cast<NoteField &>(*was); if (m.changed({"value"})) { m.hold(c, o.value); } return was; } return note_field(m.in, std::move(o)).get(); }
static void fill_midi_monitor(Maker &m, MidiMonitorOptions &o) { F(label); F(id); F(events); F(middle_c); F(rows); F(most); F(width); F(disabled); F(hidden); F(learning); F(why_disabled); }
static Component *make_midi_monitor(Maker &m, Component *) { MidiMonitorOptions o; fill_midi_monitor(m, o); return midi_monitor(m.in, std::move(o)).get(); }
static void fill_transport(Maker &m, TransportOptions &o) { F(id); F(playing); F(on_previous); F(on_next); F(on_play); F(on_stop); F(record); F(loop); F(metronome); F(on_record); F(on_loop); F(on_metronome); F(tempo); F(slowest); F(fastest); F(tempo_step); F(on_tempo); F(tempo_unit); F(tempo_says); F(position); F(resolution); F(beats); F(beat_unit); F(loop_from); F(loop_to); F(length); F(on_loop_ends); F(disabled); F(hidden); F(learning); F(why_disabled); F(disabled_parts); F(part_names); m.clock(o); }
static Component *make_transport(Maker &m, Component *was) { TransportOptions o; fill_transport(m, o); if (was) { auto &c = static_cast<Transport &>(*was); if (m.changed({"playing"})) { c.set_playing(o.playing); } if (m.changed({"record"})) { c.set_record(o.record); } if (m.changed({"loop"})) { c.set_loop(o.loop); } if (m.changed({"metronome"})) { c.set_metronome(o.metronome); } if (m.changed({"tempo_says"})) { c.set_tempo_says(o.tempo_says); } return was; } return transport(m.in, std::move(o)).get(); }
static void fill_now_playing(Maker &m, NowPlayingOptions &o) { F(title); F(artist); F(picture); F(seconds); F(at); F(on_seek); F(transport); F(disabled); F(hidden); F(learning); F(why_disabled); }
static Component *make_now_playing(Maker &m, Component *was) { NowPlayingOptions o; fill_now_playing(m, o); if (was) { auto &c = static_cast<NowPlaying &>(*was); if (m.changed({"at"})) { c.set_at(o.at); } return was; } return now_playing(m.in, std::move(o)).get(); }
static void fill_playing_card(Maker &m, PlayingCardOptions &o) { F(card); F(label); F(id); F(face_up); F(size); F(on_press); F(disabled); F(hidden); F(learning); F(why_disabled); }
static Component *make_playing_card(Maker &m, Component *was) { PlayingCardOptions o; fill_playing_card(m, o); if (was) { auto &c = static_cast<PlayingCard &>(*was); if (m.changed({"card", "face_up"})) { c.set_card(o.card, o.face_up); } return was; } return playing_card(m.in, std::move(o)).get(); }
static void fill_card_hand(Maker &m, CardHandOptions &o) { F(label); F(id); F(cards); F(fan); F(picks); F(picked); F(most); F(size); F(width); F(lets_through); F(on_play); F(on_pick); F(disabled); F(hidden); F(learning); F(why_disabled); }
static Component *make_card_hand(Maker &m, Component *was) { CardHandOptions o; fill_card_hand(m, o); if (was) { auto &c = static_cast<CardHand &>(*was); bool anew = false; if (m.changed({"cards"})) { anew = true, c.set_cards(o.cards); } if (m.changed({"picked"}) || anew) { c.pick(o.picked); } return was; } return card_hand(m.in, std::move(o)).get(); }
static void fill_card_pile(Maker &m, CardPileOptions &o) { F(label); F(id); F(count); F(top); F(face_up); F(shows_count); F(size); F(on_press); F(disabled); F(hidden); F(learning); F(why_disabled); }
static Component *make_card_pile(Maker &m, Component *was) { CardPileOptions o; fill_card_pile(m, o); if (was) { auto &c = static_cast<CardPile &>(*was); if (m.changed({"count", "top", "face_up"})) { c.set(o.count, o.top, o.face_up); } return was; } return card_pile(m.in, std::move(o)).get(); }

#undef F

const Making MAKING[] = {
    {&make_page, true},
    {&make_button, true},
    {&make_icon_button, false},
    {&make_segmented, true},
    {&make_toggle, true},
    {&make_checkbox, true},
    {&make_radio, true},
    {&make_chip, true},
    {&make_slider, true},
    {&make_fader, true},
    {&make_range_slider, true},
    {&make_dial, true},
    {&make_number, true},
    {&make_rating, true},
    {&make_cell, true},
    {&make_cell_grid, true},
    {&make_progress, true},
    {&make_progress_ring, true},
    {&make_gauge, true},
    {&make_spinner, false},
    {&make_skeleton, false},
    {&make_stat, true},
    {&make_sparkline, true},
    {&make_reading, true},
    {&make_line_chart, true},
    {&make_bar_chart, true},
    {&make_level_meter, true},
    {&make_range_bar, true},
    {&make_donut, true},
    {&make_usage_bar, true},
    {&make_badge, true},
    {&make_avatar, true},
    {&make_card, true},
    {&make_row, true},
    {&make_section, false},
    {&make_divider, false},
    {&make_text, true},
    {&make_marquee, true},
    {&make_alert, true},
    {&make_empty, false},
    {&make_timeline, false},
    {&make_steps, false},
    {&make_breadcrumb, false},
    {&make_table, true},
    {&make_qr_code, true},
    {&make_log_view, true},
    {&make_key_values, true},
    {&make_code_block, true},
    {&make_badge_row, true},
    {&make_step_progress, true},
    {&make_status_dot, true},
    {&make_tabs, true},
    {&make_dots, false},
    {&make_carousel, true},
    {&make_list, true},
    {&make_wheel, true},
    {&make_select, true},
    {&make_menu, false},
    {&make_radial, true},
    {&make_accordion, false},
    {&make_pager, true},
    {&make_bottom_bar, true},
    {&make_tree, true},
    {&make_transfer_list, true},
    {&make_tag_field, true},
    {&make_combo_box, true},
    {&make_stepper, true},
    {&make_pin_pad, false},
    {&make_pad, true},
    {&make_reorder_list, true},
    {&make_dialog, false},
    {&make_sheet, false},
    {&make_popover, false},
    {&make_chooser, false},
    {&make_toast, true},
    {&make_hint, false},
    {&make_drawer, false},
    {&make_keypad, false},
    {&make_time_picker, true},
    {&make_color_picker, true},
    {&make_calendar, true},
    {&make_date_field, true},
    {&make_date_range, true},
    {&make_time_field, true},
    {&make_duration_field, true},
    {&make_countdown, true},
    {&make_stopwatch, false},
    {&make_clock, true},
    {&make_weekdays, true},
    {&make_date_picker, true},
    {&make_level, true},
    {&make_attitude, true},
    {&make_compass, true},
    {&make_axes, true},
    {&make_thermometer, true},
    {&make_hygrometer, true},
    {&make_barometer, true},
    {&make_altimeter, true},
    {&make_air_quality, true},
    {&make_light_level, true},
    {&make_wind, true},
    {&make_battery, true},
    {&make_power_meter, true},
    {&make_position, true},
    {&make_distance, true},
    {&make_presence, true},
    {&make_tank, true},
    {&make_scale, true},
    {&make_pulse, true},
    {&make_ipv4_field, true},
    {&make_ipv6_field, true},
    {&make_prefix_field, true},
    {&make_mask_field, true},
    {&make_cidr_field, true},
    {&make_port_field, true},
    {&make_mac_field, true},
    {&make_host_field, true},
    {&make_signal, true},
    {&make_network_row, true},
    {&make_color_field, true},
    {&make_alpha_slider, true},
    {&make_channels, true},
    {&make_swatches, true},
    {&make_color_well, true},
    {&make_gradient_field, true},
    {&make_keyboard, false},
    {&make_text_field, true},
    {&make_secret_field, true},
    {&make_unseen_field, true},
    {&make_search_field, true},
    {&make_code_field, true},
    {&make_hex_field, true},
    {&make_hold_to_confirm, false},
    {&make_slide_to_confirm, false},
    {&make_read_first, true},
    {&make_envelope, true},
    {&make_waveform, true},
    {&make_scope, true},
    {&make_spectrum, true},
    {&make_keys, true},
    {&make_step_sequencer, true},
    {&make_piano_roll, true},
    {&make_clip_grid, true},
    {&make_scale_chooser, true},
    {&make_note_lanes, true},
    {&make_mpe_keys, true},
    {&make_xy_field, true},
    {&make_xyz_surface, true},
    {&make_mixer_strip, true},
    {&make_stereo_meter, true},
    {&make_note_field, true},
    {&make_midi_monitor, false},
    {&make_transport, true},
    {&make_now_playing, true},
    {&make_playing_card, true},
    {&make_card_hand, true},
    {&make_card_pile, true},
};

void Maker::part(TransportOptions &o) { fill_transport(*this, o); }
void Maker::part(ListOptions &o) { fill_list(*this, o); }
void Maker::get(const JsonValue &value, Says &to) { std::vector<Said> all; get(value, all), to = std::move(all); }

} // namespace arx::a2ui
