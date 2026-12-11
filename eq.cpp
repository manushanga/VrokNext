#include "eq.h"
#include <algorithm>
#include <cmath>

vrok::EffectSSEQ::EffectSSEQ() {
    ComponentManager *c = ComponentManager::GetSingleton();

    c->RegisterComponent(this);
    std::vector<char> bandname;
    bandname.resize(16);
    for (int i = 0; i < EQ_BAND_COUNT; i++) {
        snprintf(bandname.data(), 16, "Band%02d", i);
        c->RegisterProperty(this, bandname.data(), &_bands[i]);
    }


    c->RegisterProperty(this, "Preamp", &_preamp);

    for (int i = 0; i < EQ_BAND_COUNT; i++) {
        _bands[i].Set(0.0);
    }
    _preamp.Set(0.0);
    _shm = sharedmem_create("vrok.eq.band.values", EQ_BAND_COUNT * sizeof(float));
}

vrok::EffectSSEQ::~EffectSSEQ() {
    sharedmem_destroy(_shm);
}

void vrok::EffectSSEQ::UpdateFilters() {
    _gain = std::pow(10.0, _preamp.Get() / 20.0);
    _activeBands = 0;
    for (int i = 0; i < EQ_BAND_COUNT; ++i) {
        // Half-octave centers. Use a normalized bandpass in each peaking stage.
        const double center = 55.0 * std::exp2(i * 0.5);
        if (center >= _sampleRate * 0.5) break;
        const double amplitude = std::pow(10.0, _bands[i].Get() / 40.0);
        _mix[i] = amplitude * amplitude - 1.0;
        for (auto &channel : _filters)
            channel[i].setParams(center, _sampleRate, 2.871 * amplitude);
        ++_activeBands;
    }
}

void vrok::EffectSSEQ::PropertyChanged(PropertyBase *) {
    std::lock_guard<std::mutex> lock(_eq_setting_guard);
    UpdateFilters();
}

bool vrok::EffectSSEQ::BufferConfigChange(BufferConfig *config) {
    std::lock_guard<std::mutex> lock(_eq_setting_guard);
    if (config->channels <= 0 || config->samplerate <= 0) return false;
    _sampleRate = config->samplerate;
    _filters.assign(config->channels, {});
    UpdateFilters();
    return true;
}

bool vrok::EffectSSEQ::EffectRun(Buffer *out, Buffer **inputs, int count) {
    if (count != 1) return false;
    std::lock_guard<std::mutex> lock(_eq_setting_guard);
    auto *config = inputs[0]->GetBufferConfig();
    if (config->channels <= 0 || config->samplerate <= 0) return false;
    if (_sampleRate != config->samplerate || _filters.size() != size_t(config->channels)) {
        _sampleRate = config->samplerate;
        _filters.assign(config->channels, {});
        UpdateFilters();
    }
    out->Reset(config);
    float peaks[EQ_BAND_COUNT]{};
    auto *src = inputs[0]->GetData();
    auto *dst = out->GetData();
    for (int frame = 0; frame < config->frames; ++frame) {
        for (auto &channel : _filters) {
            double sample = *src++ * _gain;
            for (int i = 0; i < _activeBands; ++i) {
                const double band = channel[i].process(sample);
                sample += _mix[i] * band;
                peaks[i] = std::max(peaks[i], float(std::abs(band)));
            }
            *dst++ = sample;
        }
    }
    std::copy_n(peaks, EQ_BAND_COUNT, static_cast<float *>(_shm->buffer));
    return true;
}

const char *vrok::EffectSSEQ::Description() {
    return "17-band biquad equalizer";
}
