// Written by test/a2ui_table.py out of the catalogue: run.sh a2ui. Not by hand
#pragma once

// What an agent and a person are told, as catalogue/a2ui/renderer.json has it
namespace arx::a2ui {

namespace wrong {
constexpr const char *NOT_AN_OBJECT = "A message has to be an object.";
constexpr const char *VERSION = "The version has to be 1.0.";
constexpr const char *KIND = "A message has exactly one of createSurface, updateComponents, updateDataModel, deleteSurface, callRendererFunction and agentFunctionResponse.";
constexpr const char *MISSING = "{name} is missing.";
constexpr const char *UNKNOWN_PROPERTY = "There is no {name} here.";
constexpr const char *RESERVED = "{name} is reserved, and means nothing here.";
constexpr const char *WRONG = "This has to be {what}.";
constexpr const char *NO_COMPONENT = "The catalog has no component {name}.";
constexpr const char *NO_FUNCTION = "The catalog has no function {name}.";
constexpr const char *NO_CATALOG = "There is no catalog {name} here.";
constexpr const char *NO_DEFAULT_CATALOG = "Neither this nor its surface says which catalog it is from.";
constexpr const char *SURFACE_THERE = "There is a surface {name} already.";
constexpr const char *NO_SURFACE = "There is no surface {name}.";
constexpr const char *CIRCLE = "{name} would be in itself.";
constexpr const char *PARENT = "A Page can only be the root.";
constexpr const char *TWICE = "{name} is in two places. Only the first is shown.";
constexpr const char *TOO_DEEP = "{name} is deeper than {n}, and isn't shown.";
constexpr const char *DEEP_MESSAGE = "This is deeper than {n}.";
constexpr const char *TOO_MANY_SURFACES = "There can't be more than {n} surfaces.";
constexpr const char *TOO_MANY_COMPONENTS = "A surface can't have more than {n} components.";
constexpr const char *TOO_MANY_DRAWN = "Not more than {n} components are shown.";
constexpr const char *TOO_MANY_ITEMS = "Not more than {n} of {name} are shown.";
constexpr const char *TOO_MANY_VALUES = "The data can't have more than {n} values.";
constexpr const char *TOO_LARGE = "A message can't have more than {n} values.";
constexpr const char *TOO_LONG = "Only the first {n} letters of {name} are shown.";
constexpr const char *PATH = "{name} is no place in the data.";
constexpr const char *BOUND_WRONG = "What {name} is bound to has to be {what}.";
constexpr const char *PICTURE = "This app doesn't load the picture of {name}.";
constexpr const char *BOUND = "{name}: {why}";
constexpr const char *EXPRESSION = "\"{name}\" can't be read as an expression.";
constexpr const char *ARGUMENT = "{name} of {function} has to be {what}.";
constexpr const char *INDEX = "@index is only for what is made from a list.";
constexpr const char *BY_A_PERSON = "Only a person can cause {name}.";
constexpr const char *URL = "This app doesn't open that address.";
constexpr const char *BAD_PATTERN = "The pattern can't be read.";
constexpr const char *DATE = "This is no date.";
constexpr const char *AGENT_CALL = "{name} can't be called by an agent.";
constexpr const char *NO_CALL = "Nobody called {name}.";
} // namespace wrong

namespace what {
constexpr const char *STRING = "a text";
constexpr const char *NUMBER = "a number";
constexpr const char *WHOLE = "a whole number";
constexpr const char *WHOLE_FROM = "a whole number from {n}";
constexpr const char *BOOL = "true or false";
constexpr const char *LIST = "a list";
constexpr const char *LIST_FROM = "a list of at least {n}";
constexpr const char *STRINGS = "a list of texts";
constexpr const char *OBJECT = "an object";
constexpr const char *ONE_OF = "one of {all}";
constexpr const char *ID = "an id: letters, digits and _, and no digit first";
constexpr const char *CHILDREN = "a list of ids, or componentId and path";
constexpr const char *ACTION = "an event or a functionCall";
constexpr const char *WIDTH = "a number of pixels, natural or fill";
constexpr const char *ICON = "the name of an icon";
constexpr const char *COLOR = "a colour such as #3D9BFF";
constexpr const char *SCALE = "even, log or a list of points";
constexpr const char *CONDITION = "a path or a call";
constexpr const char *DIGITS = "a whole number from 0 to 20";
constexpr const char *CURRENCY = "three letters such as EUR";
constexpr const char *PATH = "a path";
} // namespace what

namespace word {
constexpr const char *NO_VIDEO = "A video can't be shown here";
constexpr const char *NO_SOUND = "This can't be played here";
constexpr const char *REQUIRED = "This field is required.";
constexpr const char *EMAIL = "Please enter a valid email address (e.g. user@example.com).";
constexpr const char *PATTERN = "This isn't written as it has to be.";
constexpr const char *SHORTEST = "Minimum length is {n}.";
constexpr const char *LONGEST = "Maximum length is {n}.";
constexpr const char *NUMBER = "Value must be a valid number.";
constexpr const char *LEAST = "Minimum value is {n}.";
constexpr const char *MOST = "Maximum value is {n}.";
constexpr const char *CHECK = "This won't do.";
} // namespace word

namespace catalog {
constexpr const char *ARXENAL = "https://arxenal.net/a2ui/arxenal.catalog.json";
constexpr const char *BASIC = "https://a2ui.org/specification/v1_0/catalogs/basic/catalog.json";
} // namespace catalog

constexpr const char *PICTURES = "^data:image/(png|jpeg|gif|webp);base64,", *LINKS = "^https?://", *EMAIL = "^[a-zA-Z0-9._%+-]+@[a-zA-Z0-9.-]+\\.[a-zA-Z]{2,}$";

} // namespace arx::a2ui
