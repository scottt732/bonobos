#include "detector.hpp"

#include <algorithm>
#include <cstring>
#include <numeric>

#include "esp_heap_caps.h"
#include "esp_log.h"
#include "tensorflow/lite/micro/micro_allocator.h"
#include "tensorflow/lite/micro/micro_resource_variable.h"
#include "tensorflow/lite/micro/schema/schema_generated.h"

namespace wake_word {

static const char *TAG = "wake_word";
static constexpr int RATE = 16000, WINDOW_MS = 30, STEP_MS = 10;
static constexpr size_t MIN_MEMORY = 64 * 1024, MAX_MEMORY = 512 * 1024;
static constexpr int MAX_VARIABLES = 24, MAX_STEP = 10;
static constexpr int SETTLE = 1000 / STEP_MS;       // A model has to hear a second before its results mean something

Features::Features()
{
    FrontendConfig config = {};
    FrontendFillConfigWithDefaults(&config);
    config.window.size_ms = WINDOW_MS;
    config.window.step_size_ms = STEP_MS;
    config.filterbank.num_channels = FEATURES;
    config.filterbank.lower_band_limit = 125;
    config.filterbank.upper_band_limit = 7500;
    config.noise_reduction.smoothing_bits = 10;
    config.noise_reduction.even_smoothing = 0.025f;
    config.noise_reduction.odd_smoothing = 0.06f;
    config.noise_reduction.min_signal_remaining = 0.05f;
    config.pcan_gain_control.enable_pcan = 1;
    config.pcan_gain_control.strength = 0.95f;
    config.pcan_gain_control.offset = 80;
    config.pcan_gain_control.gain_bits = 21;
    config.log_scale.enable_log = 1;
    config.log_scale.scale_shift = 6;
    _ready = FrontendPopulateState(&config, &_state, RATE) != 0;
}

Features::~Features()
{
    FrontendFreeStateContents(&_state);
}

bool Features::next(const int16_t *&samples, size_t &count, int8_t (&out)[FEATURES])
{
    size_t used = 0;
    const FrontendOutput made = FrontendProcessSamples(&_state, samples, count, &used);
    samples += used;
    count -= used;
    if (made.size != FEATURES) {
        return false;
    }
    // 0 to 666 becomes -128 to 127, as in training
    for (int i = 0; i < FEATURES; i++) {
        out[i] = static_cast<int8_t>(std::clamp((made.values[i] * 256 + 333) / 666 - 128, -128, 127));
    }
    return true;
}

std::unique_ptr<Detector> Detector::create(Model model)
{
    flatbuffers::Verifier verifier(model.data.get(), model.size);
    if (!tflite::VerifyModelBuffer(verifier)) {
        ESP_LOGW(TAG, "%s is not a model", model.name.c_str());
        return nullptr;
    }
    const tflite::Model *graph = tflite::GetModel(model.data.get());
    if (graph->version() != TFLITE_SCHEMA_VERSION) {
        ESP_LOGW(TAG, "%s has version %u", model.name.c_str(), static_cast<unsigned>(graph->version()));
        return nullptr;
    }
    std::unique_ptr<Detector> made(new Detector());
    auto &ops = made->_ops;
    ops.AddCallOnce();
    ops.AddVarHandle();
    ops.AddReadVariable();
    ops.AddAssignVariable();
    ops.AddReshape();
    ops.AddStridedSlice();
    ops.AddConcatenation();
    ops.AddConv2D();
    ops.AddDepthwiseConv2D();
    ops.AddFullyConnected();
    ops.AddLogistic();
    ops.AddQuantize();
    ops.AddSplitV();
    ops.AddAdd();
    ops.AddMul();
    ops.AddMean();
    ops.AddAveragePool2D();
    ops.AddMaxPool2D();
    ops.AddPad();
    ops.AddPack();

    const size_t memory = std::clamp(model.memory * 2, MIN_MEMORY, MAX_MEMORY);
    made->_memory = {static_cast<uint8_t *>(heap_caps_aligned_alloc(16, memory, MALLOC_CAP_SPIRAM)), heap_caps_free};
    if (!made->_memory) {
        return nullptr;
    }
    tflite::MicroAllocator *allocator = tflite::MicroAllocator::Create(made->_memory.get(), memory);
    tflite::MicroResourceVariables *variables = tflite::MicroResourceVariables::Create(allocator, MAX_VARIABLES);
    made->_interpreter = std::make_unique<tflite::MicroInterpreter>(graph, ops, allocator, variables);
    if (made->_interpreter->AllocateTensors() != kTfLiteOk) {
        ESP_LOGW(TAG, "%s can't run here", model.name.c_str());
        return nullptr;
    }
    const TfLiteTensor *in = made->_interpreter->input(0), *out = made->_interpreter->output(0);
    if (!in || !out || in->type != kTfLiteInt8 || in->dims->size != 3 || in->dims->data[0] != 1 || in->dims->data[1] < 1 ||
            in->dims->data[1] > MAX_STEP || in->dims->data[2] != FEATURES || out->type != kTfLiteUInt8 || out->bytes != 1) {
        ESP_LOGW(TAG, "%s is not a wake word", model.name.c_str());
        return nullptr;
    }
    made->_step = in->dims->data[1];
    made->_results.resize(model.window);
    ESP_LOGI(TAG, "%s uses %u KB", model.name.c_str(), static_cast<unsigned>(made->_interpreter->arena_used_bytes() / 1024));
    made->_model = std::move(model);
    made->forget();
    return made;
}

void Detector::forget()
{
    std::fill(_results.begin(), _results.end(), 0);
    _skip = SETTLE;
    _filled = 0;
    _closeness = 0;
}

bool Detector::hear(const int8_t (&features)[FEATURES])
{
    memcpy(_interpreter->input(0)->data.int8 + _filled * FEATURES, features, FEATURES);
    _skip = std::max(0, _skip - 1);
    if (++_filled < _step) {
        return false;
    }
    _filled = 0;
    if (_interpreter->Invoke() != kTfLiteOk) {
        return false;
    }
    _results[_next_result] = _skip > 0 ? 0 : _interpreter->output(0)->data.uint8[0];
    _next_result = (_next_result + 1) % _results.size();
    _closeness = std::accumulate(_results.begin(), _results.end(), 0) / (255.0f * _results.size());
    if (_closeness < _model.cutoff) {
        return false;
    }
    forget();           // Once for each time it is said
    _closeness = 1;
    return true;
}

} // namespace wake_word
