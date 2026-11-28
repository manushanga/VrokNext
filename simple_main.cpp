#include "component.h"
#include "componentmanager.h"
#include "eq.h"
#include "audiofiledecoder.h"
#include "metadata.h"
#include "notifier_impl.h"
#include "player.h"
#ifdef __APPLE__
#include "audioout.h"
#else
#include "pulse.h"
#endif
#include "resampler.h"
#include "threadpool.h"
#include <cassert>
using namespace vrok;
float BandValues[] = {5.0, 4.0, 3.0, 0.0, -0.2, -0.3, -0.5, -0.4, -0.3, -0.2, -0.1, 0.0, 0.0, 1.0, 2.0, 3.0, 3.0 };
Player player;
Resampler resampler;
EffectSSEQ eq;
ThreadPool pool(2);

std::string filename;

void Play(const std::string &filename);

class PlayerEv : public Player::Events {
public:
    void QueueNext() { Play(filename); }
    void OnMetadataUpdate(Metadata *metadata) {
        for (auto m : *metadata) {
            std::cout << m.first << ":" << m.second << std::endl;
        }
        Metadata::Destory(metadata);
    }
};
PlayerEv playerEv;
void Setup() {
#ifdef __APPLE__
    static DriverAudioOut out;
#else
    static DriverPulse out;
#endif
    Notify::GetInstance()->SetNotifier(new CNotifier);
    player.SetEvents(&playerEv);
    player.SetQueueNext(true);

    player.RegisterSink(&eq);
    eq.RegisterSource(&player);
    eq.RegisterSink(&resampler);
    resampler.RegisterSink(&out);
    resampler.RegisterSource(&eq);
    out.RegisterSource(&resampler);

    player.Preallocate();
    eq.Preallocate();
    resampler.Preallocate();
    out.Preallocate();

    Component* comp = ComponentManager::GetSingleton()->GetComponent("ShibatchSuperEQ:0");
    for (int i=0;i<sizeof(BandValues)/sizeof(float);i++)  {
        char bandNameBuf[16];
        snprintf(bandNameBuf, 16, "Band%02d", i);
        PropertyBase* prop = ComponentManager::GetSingleton()->GetProperty(comp, bandNameBuf);
        ComponentManager::GetSingleton()->SetProperty(comp, prop, std::to_string(BandValues[i]));
    }
    
    pool.RegisterWork(0, &player);
    pool.RegisterWork(1, &eq);
    pool.RegisterWork(0, &resampler);
    pool.RegisterWork(1, &out);

    pool.CreateThreads();
}

void Play(const std::string &filename) {
    Resource res;
    res._filename = filename;
    if (auto *decoder = AudioFileDecoder::Create(&res))
        player.SubmitForPlayback(decoder);
}
int main(int argc, char **argv) {
    if (argc != 2) {
        std::cerr << "Usage: " << argv[0] << " <audio-file>\n";
        return 1;
    }
    filename = argv[1];
    Resource resource{filename};
    auto *decoder = AudioFileDecoder::Create(&resource);
    if (!decoder) {
        std::cerr << "Cannot play " << filename << "\n";
        return 1;
    }
    Setup();
    player.SubmitForPlayback(decoder);
    pool.JoinThreads();
}
