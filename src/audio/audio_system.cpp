// ============================================================
// audio_system.cpp — AudioSystem implementation (E5d)
//
// Headless CPU audio system: all voice-state logic (time, fades,
// loops, priority stealing, bus gain/mute) runs on the main thread
// without an active audio device.  OGG clips are decoded to float
// PCM via stb_vorbis at registration time.  Streams store their
// OGG bytes and advance a simulated ring-buffer fill level during
// update() so underrun counting and buffer-low diagnostics work
// without a real audio callback.
//
// On native: device_state() reports Running (ready for wiring to
// a real miniaudio device in a future pass).
// On browser: device_state() starts as GestureLocked; unlock_audio()
// transitions it to Running after a user-gesture event.
// ============================================================

#include <mgl3d/audio.hpp>

#if defined(__clang__)
    #pragma clang diagnostic push
    #pragma clang diagnostic ignored "-Weverything"
#elif defined(__GNUC__)
    #pragma GCC diagnostic push
    #pragma GCC diagnostic ignored "-Wall"
    #pragma GCC diagnostic ignored "-Wextra"
    #pragma GCC diagnostic ignored "-Wcast-qual"
    #pragma GCC diagnostic ignored "-Wsign-compare"
#endif
#include <stb_vorbis.c>
#if defined(__clang__)
    #pragma clang diagnostic pop
#elif defined(__GNUC__)
    #pragma GCC diagnostic pop
#endif

#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <limits>
#include <vector>

#if defined(MGL3D_PLATFORM_WEB)
    #include <emscripten.h>
#endif

namespace mgl3d {

namespace {
    constexpr std::uint32_t k_max_voices = 32u;
    // Ring buffer runs "low" if fill drops below this fraction
    constexpr float k_ring_low_fraction = 0.25f;
}

// ============================================================
// ClipRecord
// ============================================================

struct ClipRecord {
    std::vector<float> samples;   // float32 interleaved PCM
    std::uint32_t sample_rate{44100};
    std::uint8_t  channels{2};
    float         duration{0.0f};
    bool          alive{false};
};

// ============================================================
// StreamRecord
// ============================================================

struct StreamRecord {
    std::vector<std::uint8_t> ogg_bytes;
    std::uint32_t buffer_frames{4096};
    std::uint32_t sample_rate{44100};
    std::uint8_t  channels{2};
    float         duration{0.0f};   // total stream duration in seconds
    bool          alive{false};
};

// ============================================================
// BusRecord
// ============================================================

struct BusRecord {
    const char*   name{nullptr};
    float         gain{1.0f};
    bool          muted{false};
    bool          alive{false};
};

// ============================================================
// VoiceRecord
// ============================================================

enum class VoiceState : std::uint8_t { Idle, Playing, Paused };
enum class VoiceKind  : std::uint8_t { Clip, Stream };

struct VoiceRecord {
    VoiceState      state{VoiceState::Idle};
    VoiceKind       kind{VoiceKind::Clip};
    AudioClipHandle   clip{};
    AudioStreamHandle stream{};
    AudioBusHandle    bus{};
    AudioLoopMode   loop_mode{AudioLoopMode::Once};
    float           loop_start{0.0f};
    float           loop_end{0.0f};   // 0 = use full clip/stream duration
    AudioPriority   priority{AudioPriority::Normal};
    float           current_time{0.0f};
    float           volume{1.0f};
    float           pan{0.0f};
    bool            spatial{false};
    Vec3            position{};
    float           min_distance{1.0f};
    float           max_distance{50.0f};
    float           duration{0.0f};  // cache from clip/stream

    // Fade state
    bool            fading{false};
    float           fade_start_vol{1.0f};
    float           fade_target_vol{1.0f};
    float           fade_elapsed{0.0f};
    float           fade_duration{1.0f};
    AudioFadeShape  fade_shape{AudioFadeShape::Linear};

    // Stream ring-buffer simulation state
    float           ring_fill{0.0f};   // frames of pre-decoded data available
    std::uint32_t   stream_underruns{0};
};

// ============================================================
// AudioSystem::Impl
// ============================================================

struct AudioSystem::Impl {
    HandlePool<AudioClipTag>   clip_pool;
    std::vector<ClipRecord>    clips;

    HandlePool<AudioStreamTag> stream_pool;
    std::vector<StreamRecord>  streams;

    HandlePool<AudioBusTag>    bus_pool;
    std::vector<BusRecord>     buses;

    HandlePool<AudioVoiceTag>  voice_pool;
    std::vector<VoiceRecord>   voices;

    AudioListenerDesc          listener_desc{};
    AudioDeviceState           device_state{AudioDeviceState::Uninitialized};
    std::uint32_t              max_voices{k_max_voices};

    // Diagnostics
    std::uint32_t stolen_total{0};
    std::uint32_t underrun_count{0};
    std::uint32_t stream_buffer_low_count{0};

    // ---- helpers -------------------------------------------

    ClipRecord* get_clip(AudioClipHandle h) noexcept {
        if (!clip_pool.is_valid(h)) { return nullptr; }
        return &clips[h.index];
    }
    const ClipRecord* get_clip(AudioClipHandle h) const noexcept {
        if (!clip_pool.is_valid(h)) { return nullptr; }
        return &clips[h.index];
    }

    StreamRecord* get_stream(AudioStreamHandle h) noexcept {
        if (!stream_pool.is_valid(h)) { return nullptr; }
        return &streams[h.index];
    }
    const StreamRecord* get_stream(AudioStreamHandle h) const noexcept {
        if (!stream_pool.is_valid(h)) { return nullptr; }
        return &streams[h.index];
    }

    BusRecord* get_bus(AudioBusHandle h) noexcept {
        if (!bus_pool.is_valid(h)) { return nullptr; }
        return &buses[h.index];
    }
    const BusRecord* get_bus(AudioBusHandle h) const noexcept {
        if (!bus_pool.is_valid(h)) { return nullptr; }
        return &buses[h.index];
    }

    VoiceRecord* get_voice(AudioVoiceHandle h) noexcept {
        if (!voice_pool.is_valid(h)) { return nullptr; }
        return &voices[h.index];
    }
    const VoiceRecord* get_voice(AudioVoiceHandle h) const noexcept {
        if (!voice_pool.is_valid(h)) { return nullptr; }
        return &voices[h.index];
    }

    // Apply one fade tick to a voice; returns current effective volume
    static float apply_fade(VoiceRecord& v, float dt) noexcept {
        if (!v.fading) { return v.volume; }
        v.fade_elapsed += dt;
        const float t = (v.fade_duration > 0.0f)
            ? std::min(v.fade_elapsed / v.fade_duration, 1.0f)
            : 1.0f;
        float alpha = t;
        if (v.fade_shape == AudioFadeShape::EqualPower) {
            // Equal-power: sin for fade-in portion, cos for fade-out
            alpha = std::sin(t * (3.14159265f * 0.5f));
        }
        v.volume = v.fade_start_vol + (v.fade_target_vol - v.fade_start_vol) * alpha;
        if (v.fade_elapsed >= v.fade_duration) {
            v.volume   = v.fade_target_vol;
            v.fading   = false;
            v.fade_elapsed = 0.0f;
        }
        return v.volume;
    }

    // Advance voice time by dt; handles loop and end-of-clip.
    // Returns true if the voice finished playing and should be stopped.
    bool advance_voice_time(VoiceRecord& v, float dt) noexcept {
        const float dur = v.duration;
        v.current_time += dt;

        switch (v.loop_mode) {
            case AudioLoopMode::Once:
                if (dur > 0.0f && v.current_time >= dur) {
                    v.current_time = dur;
                    return true; // finished
                }
                break;
            case AudioLoopMode::Loop:
                if (dur > 0.0f) {
                    while (v.current_time >= dur) {
                        v.current_time -= dur;
                    }
                }
                break;
            case AudioLoopMode::RegionLoop: {
                const float end   = (v.loop_end > 0.0f && v.loop_end <= dur) ? v.loop_end : dur;
                const float start = std::min(v.loop_start, end);
                if (v.current_time >= end) {
                    const float region_len = end - start;
                    if (region_len > 0.0f) {
                        while (v.current_time >= end) {
                            v.current_time -= region_len;
                        }
                        if (v.current_time < start) { v.current_time = start; }
                    }
                }
                break;
            }
        }
        return false;
    }

    // Advance stream ring buffer simulation; track underruns and low counts.
    void advance_stream(VoiceRecord& v, float dt) noexcept {
        if (v.kind != VoiceKind::Stream) { return; }
        const StreamRecord* sr = get_stream(v.stream);
        if (!sr) { return; }

        // Simulated sample consumption: frames consumed = dt * sample_rate
        const float consumed = dt * static_cast<float>(sr->sample_rate);
        v.ring_fill -= consumed;

        // Refill up to buffer_frames immediately (in a real system this
        // would happen on an audio thread; here we simulate instant decode)
        const auto max_fill = static_cast<float>(sr->buffer_frames);
        if (v.ring_fill < max_fill) {
            // In a real streaming decoder we'd decode here; for headless
            // simulation assume we can always top up unless at EOF.
            const bool at_eof = (v.loop_mode == AudioLoopMode::Once)
                                 && (v.current_time >= v.duration);
            if (!at_eof) {
                v.ring_fill = max_fill;
            }
        }

        if (v.ring_fill < 0.0f) {
            v.ring_fill = 0.0f;
            ++v.stream_underruns;
            ++underrun_count;
        } else if (v.ring_fill < max_fill * k_ring_low_fraction) {
            ++stream_buffer_low_count;
        }
    }

    // Attempt to acquire a voice slot.  Steals the lowest-priority playing
    // voice if no idle slot is available.
    AudioVoiceHandle acquire_voice(AudioPriority req_priority) noexcept {
        // Prefer an idle slot (one that is not currently in a valid pool entry)
        // We find the first voice slot that is Idle
        for (std::uint32_t i = 0; i < static_cast<std::uint32_t>(voices.size()); ++i) {
            // Check if this index has a live handle in the pool
            // A slot is free if voice_pool does not currently point a valid handle at it
            // In practice: check if the voice record is Idle and the pool slot is free.
            // The simplest check: if voices[i].state == Idle it is available.
            // BUT we could have a stale record from a previously released voice.
            // So we rely on the pool: if there's no valid handle pointing here it's free.
            // Acquire a new handle — the pool will either reuse slot i or create a new one.
            // This approach: just acquire and return; pool manages slot indices.
            break;
        }

        // Try to get a free slot from the pool normally
        if (voice_pool.live_count() < max_voices) {
            AudioVoiceHandle h = voice_pool.acquire();
            // Resize voices array if needed
            if (h.index >= static_cast<std::uint32_t>(voices.size())) {
                voices.resize(h.index + 1u);
            }
            voices[h.index] = VoiceRecord{};
            return h;
        }

        // Voice pool full — try to steal the lowest-priority active voice
        std::uint32_t steal_idx = std::numeric_limits<std::uint32_t>::max();
        AudioPriority steal_pri = req_priority;

        for (std::uint32_t i = 0; i < static_cast<std::uint32_t>(voices.size()); ++i) {
            if (voices[i].state != VoiceState::Playing) { continue; }
            if (voices[i].priority <= steal_pri) {
                steal_pri = voices[i].priority;
                steal_idx = i;
            }
        }

        if (steal_idx == std::numeric_limits<std::uint32_t>::max()) {
            return AudioVoiceHandle{};  // cannot steal anything
        }

        // Find the handle that owns steal_idx and release it
        // We need to find the current valid handle for this slot.
        // The generation is stored in voice_pool; we reconstruct the handle.
        const std::uint32_t gen = voice_pool.current_generation(steal_idx);
        AudioVoiceHandle old_h{steal_idx, gen};
        if (voice_pool.is_valid(old_h)) {
            voice_pool.release(old_h);
            ++stolen_total;
        }

        // Re-acquire the same slot
        AudioVoiceHandle new_h = voice_pool.acquire();
        if (new_h.index >= static_cast<std::uint32_t>(voices.size())) {
            voices.resize(new_h.index + 1u);
        }
        voices[new_h.index] = VoiceRecord{};
        return new_h;
    }
};

// ============================================================
// AudioSystem
// ============================================================

AudioSystem::AudioSystem() : impl_(std::make_unique<Impl>()) {
#if defined(MGL3D_PLATFORM_WEB)
    impl_->device_state = AudioDeviceState::GestureLocked;
#else
    impl_->device_state = AudioDeviceState::Running;
#endif
}

AudioSystem::~AudioSystem() {
    shutdown();
}

void AudioSystem::shutdown() noexcept {
    if (!impl_) { return; }
    impl_->voice_pool.clear();
    impl_->voices.clear();
    impl_->bus_pool.clear();
    impl_->buses.clear();
    impl_->stream_pool.clear();
    impl_->streams.clear();
    impl_->clip_pool.clear();
    impl_->clips.clear();
    impl_->device_state = AudioDeviceState::Uninitialized;
}

// ---- Device state -------------------------------------------

AudioDeviceState AudioSystem::device_state() const noexcept {
    return impl_->device_state;
}

void AudioSystem::unlock_audio() noexcept {
    if (impl_->device_state == AudioDeviceState::GestureLocked) {
        impl_->device_state = AudioDeviceState::Running;
    }
}

// ---- Clips --------------------------------------------------

AudioClipHandle AudioSystem::register_clip(AudioClipDesc desc) {
    AudioClipHandle h = impl_->clip_pool.acquire();
    if (h.index >= static_cast<std::uint32_t>(impl_->clips.size())) {
        impl_->clips.resize(h.index + 1u);
    }
    ClipRecord& rec = impl_->clips[h.index];
    rec = ClipRecord{};
    rec.alive = true;
    rec.sample_rate = desc.sample_rate;
    rec.channels    = desc.channels;

    if (desc.data && desc.byte_count > 0) {
        if (desc.is_ogg) {
            // Decode OGG Vorbis to short PCM, then convert to float
            int ch = 0;
            int sr = 0;
            short* raw = nullptr;
            const int n_samples = stb_vorbis_decode_memory(
                static_cast<const unsigned char*>(desc.data),
                static_cast<int>(desc.byte_count),
                &ch, &sr, &raw
            );
            if (n_samples > 0 && raw) {
                rec.sample_rate = static_cast<std::uint32_t>(sr);
                rec.channels    = static_cast<std::uint8_t>(ch);
                const std::size_t total = static_cast<std::size_t>(n_samples) * static_cast<std::size_t>(ch);
                rec.samples.resize(total);
                for (std::size_t i = 0; i < total; ++i) {
                    rec.samples[i] = static_cast<float>(raw[i]) / 32768.0f;
                }
                free(raw);  // stb_vorbis allocates with malloc
            }
        } else {
            // Raw float32 interleaved PCM
            const std::size_t float_count = desc.byte_count / sizeof(float);
            const auto* src = static_cast<const float*>(desc.data);
            rec.samples.assign(src, src + float_count);
        }
    }

    const std::size_t total_frames = rec.channels > 0
        ? rec.samples.size() / static_cast<std::size_t>(rec.channels) : 0u;
    rec.duration = rec.sample_rate > 0
        ? static_cast<float>(total_frames) / static_cast<float>(rec.sample_rate) : 0.0f;

    return h;
}

void AudioSystem::release_clip(AudioClipHandle h) noexcept {
    if (!impl_->clip_pool.is_valid(h)) { return; }
    impl_->clips[h.index] = ClipRecord{};
    impl_->clip_pool.release(h);
}

bool AudioSystem::clip_valid(AudioClipHandle h) const noexcept {
    return impl_->clip_pool.is_valid(h);
}

float AudioSystem::clip_duration(AudioClipHandle h) const noexcept {
    const ClipRecord* r = impl_->get_clip(h);
    return r ? r->duration : 0.0f;
}

// ---- Streams ------------------------------------------------

AudioStreamHandle AudioSystem::register_stream(AudioStreamDesc desc) {
    AudioStreamHandle h = impl_->stream_pool.acquire();
    if (h.index >= static_cast<std::uint32_t>(impl_->streams.size())) {
        impl_->streams.resize(h.index + 1u);
    }
    StreamRecord& rec = impl_->streams[h.index];
    rec = StreamRecord{};
    rec.alive         = true;
    rec.buffer_frames = desc.buffer_frames > 0 ? desc.buffer_frames : 4096u;

    if (desc.data && desc.byte_count > 0) {
        const auto* bytes = static_cast<const std::uint8_t*>(desc.data);
        rec.ogg_bytes.assign(bytes, bytes + desc.byte_count);

        // Query stream info and total duration via stb_vorbis
        int error = 0;
        stb_vorbis* v = stb_vorbis_open_memory(
            rec.ogg_bytes.data(),
            static_cast<int>(rec.ogg_bytes.size()),
            &error, nullptr
        );
        if (v) {
            stb_vorbis_info info = stb_vorbis_get_info(v);
            rec.sample_rate = static_cast<std::uint32_t>(info.sample_rate);
            rec.channels    = static_cast<std::uint8_t>(info.channels);
            const unsigned int total_samples = stb_vorbis_stream_length_in_samples(v);
            rec.duration = rec.sample_rate > 0
                ? static_cast<float>(total_samples) / static_cast<float>(rec.sample_rate)
                : 0.0f;
            stb_vorbis_close(v);
        }
    }
    return h;
}

void AudioSystem::release_stream(AudioStreamHandle h) noexcept {
    if (!impl_->stream_pool.is_valid(h)) { return; }
    impl_->streams[h.index] = StreamRecord{};
    impl_->stream_pool.release(h);
}

bool AudioSystem::stream_valid(AudioStreamHandle h) const noexcept {
    return impl_->stream_pool.is_valid(h);
}

float AudioSystem::stream_duration(AudioStreamHandle h) const noexcept {
    const StreamRecord* r = impl_->get_stream(h);
    return r ? r->duration : 0.0f;
}

// ---- Buses --------------------------------------------------

AudioBusHandle AudioSystem::create_bus(AudioBusDesc desc) {
    AudioBusHandle h = impl_->bus_pool.acquire();
    if (h.index >= static_cast<std::uint32_t>(impl_->buses.size())) {
        impl_->buses.resize(h.index + 1u);
    }
    BusRecord& rec = impl_->buses[h.index];
    rec = BusRecord{};
    rec.alive  = true;
    rec.name   = desc.name;
    rec.gain   = desc.gain;
    rec.muted  = desc.muted;
    return h;
}

void AudioSystem::destroy_bus(AudioBusHandle h) noexcept {
    if (!impl_->bus_pool.is_valid(h)) { return; }
    impl_->buses[h.index] = BusRecord{};
    impl_->bus_pool.release(h);
}

bool AudioSystem::bus_valid(AudioBusHandle h) const noexcept {
    return impl_->bus_pool.is_valid(h);
}

void AudioSystem::set_bus_gain(AudioBusHandle h, float gain) noexcept {
    BusRecord* r = impl_->get_bus(h);
    if (r) { r->gain = gain; }
}

float AudioSystem::bus_gain(AudioBusHandle h) const noexcept {
    const BusRecord* r = impl_->get_bus(h);
    return r ? r->gain : 0.0f;
}

void AudioSystem::set_bus_muted(AudioBusHandle h, bool muted) noexcept {
    BusRecord* r = impl_->get_bus(h);
    if (r) { r->muted = muted; }
}

bool AudioSystem::bus_muted(AudioBusHandle h) const noexcept {
    const BusRecord* r = impl_->get_bus(h);
    return r && r->muted;
}

// ---- Listener -----------------------------------------------

void AudioSystem::set_listener(AudioListenerDesc desc) noexcept {
    impl_->listener_desc = desc;
}

AudioListenerDesc AudioSystem::listener() const noexcept {
    return impl_->listener_desc;
}

// ---- Voices -------------------------------------------------

namespace {
    // Populate common voice fields from AudioPlayDesc
    void fill_voice(VoiceRecord& v, const AudioPlayDesc& desc, float duration) noexcept {
        v.volume       = desc.volume;
        v.pan          = desc.pan;
        v.loop_mode    = desc.loop_mode;
        v.loop_start   = desc.loop_start;
        v.loop_end     = desc.loop_end;
        v.priority     = desc.priority;
        v.bus          = desc.bus;
        v.spatial      = desc.spatial;
        v.position     = desc.position;
        v.min_distance = desc.min_distance;
        v.max_distance = desc.max_distance;
        v.current_time = 0.0f;
        v.duration     = duration;
        v.state        = VoiceState::Playing;
    }
}

AudioVoiceHandle AudioSystem::play_clip(AudioClipHandle clip, AudioPlayDesc desc) {
    const ClipRecord* cr = impl_->get_clip(clip);
    if (!cr) { return AudioVoiceHandle{}; }

    AudioVoiceHandle h = impl_->acquire_voice(desc.priority);
    if (!h.is_valid()) { return h; }

    VoiceRecord& v = impl_->voices[h.index];
    fill_voice(v, desc, cr->duration);
    v.kind = VoiceKind::Clip;
    v.clip = clip;
    return h;
}

AudioVoiceHandle AudioSystem::play_stream(AudioStreamHandle stream, AudioPlayDesc desc) {
    const StreamRecord* sr = impl_->get_stream(stream);
    if (!sr) { return AudioVoiceHandle{}; }

    AudioVoiceHandle h = impl_->acquire_voice(desc.priority);
    if (!h.is_valid()) { return h; }

    VoiceRecord& v = impl_->voices[h.index];
    fill_voice(v, desc, sr->duration);
    v.kind         = VoiceKind::Stream;
    v.stream       = stream;
    // Pre-fill ring buffer to buffer_frames
    v.ring_fill    = static_cast<float>(sr->buffer_frames);
    return h;
}

void AudioSystem::stop(AudioVoiceHandle h) noexcept {
    VoiceRecord* v = impl_->get_voice(h);
    if (!v) { return; }
    v->state = VoiceState::Idle;
    // Release the handle so the slot is reusable
    impl_->voice_pool.release(h);
}

void AudioSystem::pause(AudioVoiceHandle h) noexcept {
    VoiceRecord* v = impl_->get_voice(h);
    if (v && v->state == VoiceState::Playing) {
        v->state = VoiceState::Paused;
    }
}

void AudioSystem::resume(AudioVoiceHandle h) noexcept {
    VoiceRecord* v = impl_->get_voice(h);
    if (v && v->state == VoiceState::Paused) {
        v->state = VoiceState::Playing;
    }
}

void AudioSystem::seek(AudioVoiceHandle h, float seconds) noexcept {
    VoiceRecord* v = impl_->get_voice(h);
    if (!v) { return; }
    v->current_time = std::max(0.0f, seconds);
    if (v->duration > 0.0f) {
        v->current_time = std::min(v->current_time, v->duration);
    }
    // For streams: reset ring buffer fill after a seek
    if (v->kind == VoiceKind::Stream) {
        const StreamRecord* sr = impl_->get_stream(v->stream);
        if (sr) { v->ring_fill = static_cast<float>(sr->buffer_frames); }
    }
}

void AudioSystem::set_volume(AudioVoiceHandle h, float volume) noexcept {
    VoiceRecord* v = impl_->get_voice(h);
    if (v) { v->volume = volume; }
}

void AudioSystem::set_pan(AudioVoiceHandle h, float pan) noexcept {
    VoiceRecord* v = impl_->get_voice(h);
    if (v) { v->pan = pan; }
}

void AudioSystem::set_spatial_position(AudioVoiceHandle h, Vec3 position) noexcept {
    VoiceRecord* v = impl_->get_voice(h);
    if (v) {
        v->spatial   = true;
        v->position  = position;
    }
}

// ---- Fades --------------------------------------------------

void AudioSystem::fade_to(AudioVoiceHandle h, float target_volume,
                           float duration_seconds, AudioFadeShape shape) noexcept {
    VoiceRecord* v = impl_->get_voice(h);
    if (!v) { return; }
    v->fading           = true;
    v->fade_start_vol   = v->volume;
    v->fade_target_vol  = target_volume;
    v->fade_elapsed     = 0.0f;
    v->fade_duration    = std::max(0.0f, duration_seconds);
    v->fade_shape       = shape;
}

void AudioSystem::cross_fade(AudioVoiceHandle from_voice, AudioVoiceHandle to_voice,
                              float duration_seconds, AudioFadeShape shape) noexcept {
    fade_to(from_voice, 0.0f, duration_seconds, shape);
    // The "to" voice fades in from its current volume to its max
    VoiceRecord* to = impl_->get_voice(to_voice);
    if (to) {
        const float target = to->volume;
        to->volume        = 0.0f;
        fade_to(to_voice, target, duration_seconds, shape);
    }
}

// ---- Voice queries ------------------------------------------

bool AudioSystem::voice_valid(AudioVoiceHandle h) const noexcept {
    return impl_->voice_pool.is_valid(h);
}

bool AudioSystem::voice_playing(AudioVoiceHandle h) const noexcept {
    const VoiceRecord* v = impl_->get_voice(h);
    return v && v->state == VoiceState::Playing;
}

bool AudioSystem::voice_paused(AudioVoiceHandle h) const noexcept {
    const VoiceRecord* v = impl_->get_voice(h);
    return v && v->state == VoiceState::Paused;
}

float AudioSystem::voice_time(AudioVoiceHandle h) const noexcept {
    const VoiceRecord* v = impl_->get_voice(h);
    return v ? v->current_time : 0.0f;
}

float AudioSystem::voice_volume(AudioVoiceHandle h) const noexcept {
    const VoiceRecord* v = impl_->get_voice(h);
    return v ? v->volume : 0.0f;
}

float AudioSystem::voice_pan(AudioVoiceHandle h) const noexcept {
    const VoiceRecord* v = impl_->get_voice(h);
    return v ? v->pan : 0.0f;
}

// ---- Update -------------------------------------------------

void AudioSystem::update(float dt) noexcept {
    if (dt <= 0.0f) { return; }

    const std::uint32_t n = static_cast<std::uint32_t>(impl_->voices.size());
    for (std::uint32_t i = 0; i < n; ++i) {
        const std::uint32_t gen = impl_->voice_pool.current_generation(i);
        AudioVoiceHandle h{i, gen};
        if (!impl_->voice_pool.is_valid(h)) { continue; }

        VoiceRecord& v = impl_->voices[i];
        if (v.state != VoiceState::Playing) { continue; }

        // Typed muted continuation: advance clock even when bus is muted or
        // device is muted/interrupted, so the voice rejoins at the correct position.
        Impl::apply_fade(v, dt);

        const bool finished = impl_->advance_voice_time(v, dt);
        impl_->advance_stream(v, dt);

        if (finished) {
            v.state = VoiceState::Idle;
            impl_->voice_pool.release(h);
        }
    }
}

// ---- Voice pool capacity ------------------------------------

void AudioSystem::set_voice_limit(std::uint32_t max_voices) noexcept {
    if (!impl_) { return; }
    constexpr std::uint32_t lo = 1u;
    constexpr std::uint32_t hi = k_max_voices;
    impl_->max_voices = (max_voices < lo) ? lo : (max_voices > hi) ? hi : max_voices;
}

std::uint32_t AudioSystem::voice_limit() const noexcept {
    return impl_ ? impl_->max_voices : 0u;
}

// ---- Diagnostics --------------------------------------------

AudioDiagnostics AudioSystem::diagnostics() const noexcept {
    AudioDiagnostics d;
    d.device_state    = impl_->device_state;
    d.max_voices      = impl_->max_voices;
    d.stolen_total    = impl_->stolen_total;
    d.underrun_count  = impl_->underrun_count;
    d.stream_buffer_low_count = impl_->stream_buffer_low_count;

    // Count live resources
    d.clips_registered  = static_cast<std::uint32_t>(impl_->clip_pool.live_count());
    d.streams_registered = static_cast<std::uint32_t>(impl_->stream_pool.live_count());
    d.buses_active      = static_cast<std::uint32_t>(impl_->bus_pool.live_count());
    d.active_voices     = static_cast<std::uint32_t>(impl_->voice_pool.live_count());

    return d;
}

} // namespace mgl3d
