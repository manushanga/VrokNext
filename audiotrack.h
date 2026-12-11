/** AudioTrack output for Android
 * Copyright (C) Madura A.
 *
 * SPDX-License-Identifier: MIT
 */
#ifndef AUDIOTRACK_H
#define AUDIOTRACK_H

#include "driver.h"

namespace vrok {

class DriverAudioTrack : public Driver {
private:
    atomic<bool> _new_resource;
    void initAudioTrack(BufferConfig *config);
    void finiAudioTrack(BufferConfig *config);
    bool _init;

protected:
public:
    DriverAudioTrack();
    void ThreadStart();
    void ThreadEnd();
    virtual ~DriverAudioTrack();
    bool BufferConfigChange(BufferConfig *config);
    bool DriverRun(Buffer *buffer);

    vrok::ComponentType ComponentType() { return vrok::ComponentType::Driver; }
    Component *CreateSelf() { return new DriverAudioTrack(); }
    const char *ComponentName() { return "AudioTrack  Driver"; }
    const char *Description() { return "Android AudioTrack"; }
    const char *Author() { return "Madura A."; }
    const char *License() { return "MIT"; }
};
}
#endif // AUDIOOUT_H
