#include "assistant.hpp"

#include <optional>

#include "assistant_choice.hpp"
#include "cJSON.h"
#include "ha_link.hpp"
#include "lvgl.h"

namespace voice {

static constexpr uint32_t PERIOD_MS = 200;
static constexpr uint32_t LOOKED_MS = 2500;     // Settings asks for the name once a second

class HaLink: public Home {
public:
    bool connected() override
    {
        return ha_link::get(SIZE_MAX).connected;
    }

    std::string mac() override
    {
        return ha_link::mac();
    }

    bool ever_answered() override
    {
        return ha_link::actions_answered();
    }

    uint32_t ask(const std::string &question) override
    {
        // Templates are only rendered along with an action that returns something. This one just reads, and finds nothing.
        return ha_link::call({.name = "recorder.get_statistics",
                              .data = {{"start_time", "2026-01-01 00:00:00"}, {"end_time", "2026-01-01 00:05:00"},
                                       {"statistic_ids", "sensor.bonobos_none"}, {"period", "hour"}, {"types", "mean"}},
                              .templates = {},
                              .answer = question});
    }

    uint32_t choose(const std::string &entity, const std::string &option) override
    {
        return ha_link::call({.name = "select.select_option",
                              .data = {{"entity_id", entity}, {"option", option}},
                              .templates = {},
                              .answer = {}});
    }

    Reply reply(uint32_t call, std::string &answer) override
    {
        switch (ha_link::call_state(call)) {
        case ha_link::CallState::Waiting:
            return Reply::Waiting;
        case ha_link::CallState::Failed:
            return Reply::Failed;
        case ha_link::CallState::Lost:
            return Reply::Lost;
        case ha_link::CallState::Done:
            break;
        }
        cJSON *json = cJSON_Parse(ha_link::call_data(call).c_str());
        const char *text = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(json, "response"));
        answer = text ? text : "";
        cJSON_Delete(json);
        return Reply::Done;
    }
};

static HaLink s_home;
static std::optional<AssistantChoice> s_choice;
static uint32_t s_name_looked, s_page_looked;
static bool s_page_open = false;

// Runs on after a page closed, so that a choice made there still gets to Home Assistant
static AssistantChoice &choice()
{
    if (!s_choice) {
        s_choice.emplace(s_home);
        lv_timer_create([](lv_timer_t *) {
            using Interest = AssistantChoice::Interest;
            const bool page = s_page_open && lv_tick_elaps(s_page_looked) < LOOKED_MS;
            const bool name = lv_tick_elaps(s_name_looked) < LOOKED_MS;
            s_page_open = page;
            s_choice->tick(lv_tick_get(), page ? Interest::All : name ? Interest::Name : Interest::None);
        }, PERIOD_MS, nullptr);
    }
    return *s_choice;
}

std::string assistant_name()
{
    s_name_looked = lv_tick_get();
    return choice().view().name;
}

std::optional<bool> home_answers()
{
    s_name_looked = lv_tick_get();
    return choice().view().answers;
}

AssistantView assistant()
{
    s_page_looked = lv_tick_get();
    s_page_open = true;
    return choice().view();
}

void assistant_opened()
{
    choice().opened();
}

void choose_assistant(const std::string &id)
{
    choice().choose(id);
}

} // namespace voice
