#pragma once
#include <mgl3d/export.hpp>
#include <mgl3d/handle.hpp>
#include <mgl3d/math.hpp>
#include <cstdint>
#include <memory>

namespace mgl3d {

// ============================================================
// Handle tags
// ============================================================

struct AudioClipTag {};    using AudioClipHandle   = Handle<AudioClipTag>;
struct AudioStreamTag {};  using AudioStreamHandle = Handle<AudioStreamTag>;
struct AudioBusTag {};     using AudioBusHandle    = Handle<AudioBusTag>;
struct AudioVoiceTag {};   using AudioVoiceHandle  = Handle<AudioVoiceTag>;

// ============================================================
// Enumerations
// ============================================================

enum class AudioLoopMode    : std::uint8_t {
    Once,        // play once and stop
    Loop,        // loop back to start gaplessly
    RegionLoop   // loop between loop_start..loop_end timestamps
};

enum class AudioFadeShape   : std::uint8_t {
    Linear,      // linear gain ramp
    EqualPower   // equal-power (sine/cosine) ramp for cross-fades
};

enum class AudioPriority    : std::uint8_t {
    Background = 0,
    Normal     = 1,
    High       = 2,
    Critical   = 3
};

enum class AudioDeviceState : std::uint8_t {
    Uninitialized, // AudioSystem not yet started
    Running,       // device active; audio plays normally
    Muted,         // device muted; voices advance clocks (typed muted continuation)
    GestureLocked, // browser AudioContext suspended until user gesture
    Interrupted,   // OS interruption (phone call, focus loss)
    Unavailable    // no audio device on this system
};

// ============================================================
// Descriptors
// ============================================================

// Short clip — fully decoded to memory at register_clip().
// Pass is_ogg=false for raw float32 interleaved PCM; true for OGG Vorbis bytes.
struct AudioClipDesc {
    const void*  data{nullptr};
    std::uint32_t byte_count{0};
    std::uint32_t sample_rate{44100};
    std::uint8_t  channels{2};
    bool          is_ogg{false};
};

// Streaming resource — OGG Vorbis bytes decoded on demand via bounded ring buffer.
struct AudioStreamDesc {
    const void*  data{nullptr};
    std::uint32_t byte_count{0};
    std::uint32_t buffer_frames{4096}; // ring buffer capacity in PCM frames
};

struct AudioBusDesc {
    const char*  name{nullptr};
    float        gain{1.0f};
    bool         muted{false};
};

struct AudioListenerDesc {
    Vec3 position{};
    Vec3 forward{0.0f, 0.0f, -1.0f};
    Vec3 up{0.0f, 1.0f, 0.0f};
};

struct AudioPlayDesc {
    float          volume{1.0f};
    float          pan{0.0f};               // -1=left, 0=centre, +1=right
    AudioLoopMode  loop_mode{AudioLoopMode::Once};
    float          loop_start{0.0f};        // seconds (RegionLoop)
    float          loop_end{0.0f};          // seconds (RegionLoop; 0 = end of clip)
    AudioPriority  priority{AudioPriority::Normal};
    AudioBusHandle bus{};                   // {} = master bus
    bool           spatial{false};
    Vec3           position{};
    float          min_distance{1.0f};
    float          max_distance{50.0f};
};

// ============================================================
// Diagnostics
// ============================================================

struct AudioDiagnostics {
    std::uint32_t    active_voices{0};
    std::uint32_t    max_voices{0};
    std::uint32_t    stolen_total{0};
    std::uint32_t    underrun_count{0};
    std::uint32_t    stream_buffer_low_count{0};
    std::uint32_t    clips_registered{0};
    std::uint32_t    streams_registered{0};
    std::uint32_t    buses_active{0};
    AudioDeviceState device_state{AudioDeviceState::Uninitialized};
};

// ============================================================
// AudioSystem
// ============================================================

class MGL3D_API AudioSystem final {
public:
    AudioSystem();
    ~AudioSystem();
    void shutdown() noexcept;

    // ---- Device state ----------------------------------------

    [[nodiscard]] AudioDeviceState device_state() const noexcept;
    // Browser: transitions GestureLocked→Running after a user-gesture event.
    // Native: no-op (device starts automatically).
    void unlock_audio() noexcept;

    // ---- Clips -----------------------------------------------

    [[nodiscard]] AudioClipHandle  register_clip(AudioClipDesc desc);
    void                           release_clip(AudioClipHandle h) noexcept;
    [[nodiscard]] bool             clip_valid(AudioClipHandle h) const noexcept;
    [[nodiscard]] float            clip_duration(AudioClipHandle h) const noexcept;

    // ---- Streams ---------------------------------------------

    [[nodiscard]] AudioStreamHandle register_stream(AudioStreamDesc desc);
    void                            release_stream(AudioStreamHandle h) noexcept;
    [[nodiscard]] bool              stream_valid(AudioStreamHandle h) const noexcept;
    [[nodiscard]] float             stream_duration(AudioStreamHandle h) const noexcept;

    // ---- Buses -----------------------------------------------

    [[nodiscard]] AudioBusHandle create_bus(AudioBusDesc desc = {});
    void                         destroy_bus(AudioBusHandle h) noexcept;
    [[nodiscard]] bool           bus_valid(AudioBusHandle h) const noexcept;
    void                         set_bus_gain(AudioBusHandle h, float gain) noexcept;
    [[nodiscard]] float          bus_gain(AudioBusHandle h) const noexcept;
    void                         set_bus_muted(AudioBusHandle h, bool muted) noexcept;
    [[nodiscard]] bool           bus_muted(AudioBusHandle h) const noexcept;

    // ---- 3D listener -----------------------------------------

    void                              set_listener(AudioListenerDesc desc) noexcept;
    [[nodiscard]] AudioListenerDesc   listener() const noexcept;

    // ---- Voices ----------------------------------------------

    // play_clip: one-shot or looping clip voice.  Returns invalid handle if
    // the clip is invalid or voice pool is full and no lower-priority voice exists.
    [[nodiscard]] AudioVoiceHandle play_clip(AudioClipHandle clip, AudioPlayDesc desc = {});

    // play_stream: streaming voice with bounded ring-buffer decode.
    [[nodiscard]] AudioVoiceHandle play_stream(AudioStreamHandle stream, AudioPlayDesc desc = {});

    void stop(AudioVoiceHandle h) noexcept;
    void pause(AudioVoiceHandle h) noexcept;
    void resume(AudioVoiceHandle h) noexcept;
    void seek(AudioVoiceHandle h, float seconds) noexcept;
    void set_volume(AudioVoiceHandle h, float volume) noexcept;
    void set_pan(AudioVoiceHandle h, float pan) noexcept;
    void set_spatial_position(AudioVoiceHandle h, Vec3 position) noexcept;

    // ---- Fades -----------------------------------------------

    // Fade voice volume to target over duration_seconds.
    // On completion, voice continues at target_volume (Once) or loops (Loop/RegionLoop).
    void fade_to(AudioVoiceHandle h, float target_volume, float duration_seconds,
                 AudioFadeShape shape = AudioFadeShape::Linear) noexcept;

    // Cross-fade: fade from_voice out while fading to_voice in over duration_seconds.
    // to_voice should already be playing (or at least paused at t=0) before calling this.
    void cross_fade(AudioVoiceHandle from_voice, AudioVoiceHandle to_voice,
                    float duration_seconds,
                    AudioFadeShape shape = AudioFadeShape::Linear) noexcept;

    // ---- Voice queries ----------------------------------------

    [[nodiscard]] bool  voice_valid(AudioVoiceHandle h)   const noexcept;
    [[nodiscard]] bool  voice_playing(AudioVoiceHandle h) const noexcept;
    [[nodiscard]] bool  voice_paused(AudioVoiceHandle h)  const noexcept;
    [[nodiscard]] float voice_time(AudioVoiceHandle h)    const noexcept;
    [[nodiscard]] float voice_volume(AudioVoiceHandle h)  const noexcept;
    [[nodiscard]] float voice_pan(AudioVoiceHandle h)     const noexcept;

    // ---- Voice pool capacity (quality coordination) ----------

    // Change the runtime voice limit (clamped to [1, 32]).
    void set_voice_limit(std::uint32_t max_voices) noexcept;
    [[nodiscard]] std::uint32_t voice_limit() const noexcept;

    // ---- Update and diagnostics -------------------------------

    // Call once per fixed tick (or presentation frame for presentation-domain audio).
    void update(float dt) noexcept;

    [[nodiscard]] AudioDiagnostics diagnostics() const noexcept;

    struct Impl;
private:
    std::unique_ptr<Impl> impl_;
};

} // namespace mgl3d
