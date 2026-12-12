#pragma once
#include "PowerFSM.h"
#include "SPILock.h"
#include "UptimeClock.h"
#include "concurrency/OSThread.h"
#include "configuration.h"
#include "main.h"
#include "mesh/Throttle.h"
#include "sleep.h"
#include <atomic>
#include <memory>

#ifdef HAS_I2S
#include <esp_heap_caps.h>
#include <AudioFileSourcePROGMEM.h>
#include <AudioGeneratorRTTTL.h>
#include <AudioOutputI2S.h>
#include <ESP8266SAM.h>
#include <AudioLogger.h>

// A board with an I2S amplifier opts in by defining AUDIO_AMP_ENABLE(on) in its variant.h to power the
// amp on/off around playback (e.g. an enable pin on an I/O expander). The includes below expose the
// expander instances (io / mcpIoExpander) those macros typically reference.
#ifdef USE_PCA95X5
#include PCA95X5_INC
extern PCA95X5_CLS io;
#endif

#ifdef USE_MCP23017
#include "platform/esp32/ExtensionIOMCP23017.h"
#endif

#define AUDIO_THREAD_INTERVAL_MS 100

#ifndef AUDIO_OUTPUT_GAIN
#define AUDIO_OUTPUT_GAIN 0.2f
#endif

class AudioThread : public concurrency::OSThread
{
  public:
    AudioThread() : OSThread("Audio") { initOutput(); }

    bool ensureAudioReady()
    {
        if (audioReady)
            return true;
        audioReady = audioOut->begin();
#ifdef MESHTASTIC_AUDIO_DIAGNOSTICS
        LOG_INFO("AUDIO_DIAG I2S ready=%u dmaFree=%u dmaLargest=%u internalFree=%u", (unsigned)audioReady,
                 (unsigned)heap_caps_get_free_size(MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL),
                 (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL),
                 (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT));
#endif
        return audioReady;
    }

    bool beginRttl(const void *data, uint32_t len)
    {
#ifdef MESHTASTIC_AUDIO_DIAGNOSTICS
        LOG_INFO("AUDIO_DIAG beginRttl len=%u active=%u free=%u largest=%u", (unsigned)len,
                 i2sRtttl ? (unsigned)i2sRtttl->isRunning() : 0U,
                 (unsigned)heap_caps_get_free_size(MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL),
                 (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL));
        LOG_INFO("AUDIO_DIAG internalFree=%u psramFree=%u",
                 (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT),
                 (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
#endif
        pianoOff(); // a ringtone takes the speaker from the piano
        if (i2sRtttl != nullptr)
            stop();
        if (!ensureAudioReady()) {
#ifdef MESHTASTIC_AUDIO_DIAGNOSTICS
            LOG_WARN("AUDIO_DIAG beginRttl rejected: I2S driver unavailable");
#endif
            return false;
        }
        ampEnable(true);
        setCPUFast(true);
        rtttlFile = std::unique_ptr<AudioFileSourcePROGMEM>(new AudioFileSourcePROGMEM(data, len));
        i2sRtttl = std::unique_ptr<AudioGeneratorRTTTL>(new AudioGeneratorRTTTL());
#ifdef AUDIO_RTTTL_SAMPLE_RATE
        i2sRtttl->SetRate(AUDIO_RTTTL_SAMPLE_RATE);
#endif
        if (i2sRtttl->begin(rtttlFile.get(), audioOut.get())) {
#ifdef MESHTASTIC_AUDIO_DIAGNOSTICS
            LOG_INFO("AUDIO_DIAG RTTTL started free=%u largest=%u", (unsigned)heap_caps_get_free_size(MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL),
                     (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL));
#endif
            playLeadIn();
            return true;
        }
#ifdef MESHTASTIC_AUDIO_DIAGNOSTICS
        LOG_ERROR("AUDIO_DIAG RTTTL begin failed free=%u largest=%u", (unsigned)heap_caps_get_free_size(MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL),
                  (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL));
#endif
        i2sRtttl.reset();
        rtttlFile.reset();
        audioOut->stop();
        setCPUFast(false);
        ampEnable(false);
        return false;
    }

    // Also handles actually playing the RTTTL, needs to be called in loop
    bool isPlaying()
    {
        bool playing = false;
        if (i2sRtttl != nullptr)
            playing = i2sRtttl->isRunning() && i2sRtttl->loop();
#ifdef MESHTASTIC_AUDIO_DIAGNOSTICS
        if (!diagnosticPlayStateKnown || playing != diagnosticWasPlaying) {
            LOG_INFO("AUDIO_DIAG playback state=%s", playing ? "playing" : "stopped");
            diagnosticWasPlaying = playing;
            diagnosticPlayStateKnown = true;
        }
#endif
        return playing;
    }

    void stop()
    {
        pianoOff();
        if (i2sRtttl != nullptr) {
            i2sRtttl->stop();
            i2sRtttl = nullptr;
        }
        rtttlFile = nullptr;

        setCPUFast(false);
        ampEnable(false);
    }

    void readAloud(const char *text)
    {
        pianoOff();
        if (i2sRtttl != nullptr) {
            i2sRtttl->stop();
            i2sRtttl = nullptr;
        }

        if (!ensureAudioReady())
            return;
        ampEnable(true);
        if (audioOut->begin())
            playLeadIn();
        auto sam = std::unique_ptr<ESP8266SAM>(new ESP8266SAM);
        sam->Say(audioOut.get(), text);
        setCPUFast(false);
        audioOut->stop();
        ampEnable(false);
    }

    // The MUI's piano (called from the UI task): strike a note of hz Hz; it is played from runOnce and
    // rings out by itself (AudioPiano.cpp)
    void pianoStrike(uint16_t hz);

  protected:
    int32_t runOnce() override
    {
        canSleep = true; // Assume we should not keep the board awake
        if (piano || pianoTail.load(std::memory_order_relaxed) != pianoHead.load(std::memory_order_acquire)) {
            canSleep = false;
            return pianoRun();
        }

        // if (i2sRtttl != nullptr && i2sRtttl->isRunning()) {
        //     i2sRtttl->loop();
        // }
        return AUDIO_THREAD_INTERVAL_MS;
    }

  private:
    // Amps like the NS4150 need time to leave shutdown, longer when the enable is an I/O expander write.
    // Without a variant's AUDIO_AMP_SETTLE_MS the short system tones are over before any audio gets out.
    static void ampEnable(bool on)
    {
#ifdef AUDIO_AMP_ENABLE
        AUDIO_AMP_ENABLE(on);
#ifdef AUDIO_AMP_SETTLE_MS
        if (on)
            delay(AUDIO_AMP_SETTLE_MS);
#endif
#else
        (void)on;
#endif
    }

    // A codec that swallows its first frames after power-up defines AUDIO_TAKE_LEAD_IN_MS() (consume-once).
    void playLeadIn()
    {
#ifdef AUDIO_TAKE_LEAD_IN_MS
        const uint32_t leadInMs = AUDIO_TAKE_LEAD_IN_MS();
        if (!leadInMs)
            return;
        const uint32_t until = Time::timerEndsAtMillis(leadInMs);
        int16_t silence[2] = {0, 0};
        while (!Throttle::deadlinePassed(until)) {
            if (!audioOut->ConsumeSample(silence))
                delay(1);
        }
#endif
    }

    void initOutput()
    {
#ifdef MESHTASTIC_AUDIO_DIAGNOSTICS
        audioLogger = &DEBUG_PORT;
        LOG_WARN("AUDIO_DIAG enabled: I2S port=1 pins bck=%d ws=%d dout=%d mclk=%d", DAC_I2S_BCK, DAC_I2S_WS, DAC_I2S_DOUT,
                 DAC_I2S_MCLK);
#endif
        audioOut = std::unique_ptr<AudioOutputI2S>(new AudioOutputI2S(1, AudioOutputI2S::EXTERNAL_I2S, 4));
        audioOut->SetPinout(DAC_I2S_BCK, DAC_I2S_WS, DAC_I2S_DOUT, DAC_I2S_MCLK);
        audioOut->SetGain(AUDIO_OUTPUT_GAIN);
        ensureAudioReady();
    };

    // the piano: the notes the UI task struck, and the synth while it sounds (in PSRAM, made on the first
    // note and freed again when it has been quiet a while, so it takes no internal RAM at boot)
    static constexpr uint8_t pianoQueueSize = 8;
    uint16_t pianoQueue[pianoQueueSize] = {};
    std::atomic<uint8_t> pianoHead{0}, pianoTail{0};
    struct PianoSynth *piano = nullptr;
    int32_t pianoRun();
    void pianoOff();

    bool audioReady = false;
#ifdef MESHTASTIC_AUDIO_DIAGNOSTICS
    bool diagnosticWasPlaying = false;
    bool diagnosticPlayStateKnown = false;
#endif
    std::unique_ptr<AudioGeneratorRTTTL> i2sRtttl = nullptr;
    std::unique_ptr<AudioOutputI2S> audioOut = nullptr;

    std::unique_ptr<AudioFileSourcePROGMEM> rtttlFile = nullptr;
};

#endif
