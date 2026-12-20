#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

extern "C" {
#include "frontend.h"
#include "frontend_util.h"
}
#include "tensorflow/lite/micro/micro_interpreter.h"
#include "tensorflow/lite/micro/micro_mutable_op_resolver.h"

namespace wake_word {

static constexpr int FEATURES = 40;             // For every 10 ms of sound

/** Sound at 16 kHz in, features out, in the way microWakeWord trains its models */
class Features {
public:
    Features();
    ~Features();
    Features(const Features &) = delete;
    Features &operator=(const Features &) = delete;

    explicit operator bool() const { return _ready; }
    /** Takes some of the samples and moves past them. True when it filled `out`. */
    bool next(const int16_t *&samples, size_t &count, int8_t (&out)[FEATURES]);

private:
    FrontendState _state = {};
    bool _ready = false;
};

/** One wake word */
class Detector {
public:
    struct Model {
        std::shared_ptr<uint8_t> data;          // Aligned to 16 bytes
        size_t size = 0;
        std::string name;
        float cutoff = 0.97f;                   // From 0 to 1
        int window = 5;                         // Results to average
        size_t memory = 0;                      // What its author measured, or 0
    };

    /** Null when the file is not a model this can run */
    static std::unique_ptr<Detector> create(Model model);

    /** True when the word was just said */
    bool hear(const int8_t (&features)[FEATURES]);
    void forget();                              // Before sound that doesn't follow on

    const std::string &name() const { return _model.name; }
    float closeness() const { return _closeness; }    // How sure it was just now, from 0 to 1

private:
    static constexpr int OPS = 20;

    Detector() = default;

    Model _model;
    std::unique_ptr<uint8_t, void (*)(void *)> _memory{nullptr, nullptr};
    tflite::MicroMutableOpResolver<OPS> _ops;
    std::unique_ptr<tflite::MicroInterpreter> _interpreter;
    std::vector<uint8_t> _results;
    size_t _next_result = 0;
    int _step = 0;                              // Feature sets the model takes at a time
    int _filled = 0;
    int _skip = 0;
    float _closeness = 0;
};

} // namespace wake_word
