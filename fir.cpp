#include "fir.h"
#include <algorithm>

vrok::EffectFIR::EffectFIR() : _meter("out") {
    ComponentManager *c = ComponentManager::GetSingleton();

    c->RegisterComponent(this);
    c->RegisterProperty(this, "blend", &_blend);
    c->RegisterProperty(this, "drive", &_drive);

    c->RegisterProperty(this, "lp_freq", &_lp_freq);
    c->RegisterProperty(this, "hp_freq", &_hp_freq);
    c->RegisterProperty(this, "dry_vol", &_dry_vol);
    c->RegisterProperty(this, "wet_vol", &_wet_vol);

    _blend.Set(9);
    _drive.Set(1);

    _lp_freq.Set(150.0f);
    _hp_freq.Set(50.0f);

    _wet_vol.Set(0.5);
    _dry_vol.Set(0.5);

}

bool vrok::EffectFIR::EffectRun(Buffer *out, Buffer **inputs, int count) {
    if (count != 1) return false;
    auto *config = inputs[0]->GetBufferConfig();
    out->Reset(config);
    std::copy_n(inputs[0]->GetData(), config->frames * config->channels, out->GetData());
    return true;
}

void vrok::EffectFIR::PropertyChanged(PropertyBase *) {}

bool vrok::EffectFIR::BufferConfigChange(BufferConfig *config) {
    DBG(0, "bufferchange fot vu");
    _meter.SetBufferConfig(config);

    return true;
}
