#include "Engine/Scene/Components/AudioSource.h"

#include <cmath>
#include <utility>

#include "Engine/Platform/Audio/AudioSystem.h"
#include "Engine/Platform/Audio/SoundClip.h"
#include "Engine/Scene/EngineServices.h"
#include "Engine/Scene/Transform.h"
#include "Engine/Utility/Assert.h"

#if ENGINE_DEBUG_TOOLS
#include <array>
#include <format>
#include <string>

#include "Engine/Scene/DebugCode.h"
#include "Engine/Scene/IDebugGui.h"
#include "Engine/Utility/CodeLiteral.h"
#include "Engine/Utility/DebugLanguage.h"

namespace {
    /// @brief バスの名前（コードの識別子なので訳さない。AudioBus の順）。
    constexpr std::array<const char*, 2> kBusNames = { "Music", "Effects" };
    static_assert(static_cast<int>(Engine::AudioBus::Music) == 0 && static_cast<int>(Engine::AudioBus::Effects) == 1, "kBusNames must follow the order of AudioBus.");
    static_assert(kBusNames.size() == Engine::kAudioBusCount, "kBusNames must name every AudioBus.");

    /// @brief デバッグの窓の欄の範囲と速さ。距離は 0 < 近い < 遠い でないとセッターがアサートで止まるので、欄の範囲で守る。
    constexpr float kVolumeDragSpeed = 0.01f;
    constexpr float kPitchDragSpeed = 0.01f;
    constexpr float kMinPitch = 0.25f;
    constexpr float kMaxPitch = 4.0f;
    constexpr float kDistanceDragSpeed = 0.05f;
    constexpr float kMinDistanceLimit = 0.01f;
    constexpr float kMaxDistanceLimit = 1000.0f;
    constexpr float kDistanceGap = 0.01f;
} // namespace
#endif

namespace Engine {
    AudioSource::AudioSource() = default;

    AudioSource::~AudioSource() = default;

    void AudioSource::SetClip(std::shared_ptr<const SoundClip> clip) {
        m_clip = std::move(clip);
        RebuildPlayback();
    }

    void AudioSource::SetBus(AudioBus bus) {
        if (m_bus == bus) {
            return;
        }
        m_bus = bus;
        RebuildPlayback();
    }

    void AudioSource::SetSpatial(bool isSpatial) {
        if (isSpatial) {
            UpdateEmitterPosition();
        }
        m_playback.SetSpatial(isSpatial);
    }

    void AudioSource::Play() {
        // 止まっている AudioSource は鳴らさない（Unity と同じ。LateUpdate が来ないので、3D の位置も古いままになる）
        if (!IsActiveAndEnabled()) {
            return;
        }
        if (m_playback.IsSpatial()) {
            UpdateEmitterPosition();
        }
        m_playback.Play();
    }

    void AudioSource::PlayOneShot(const std::shared_ptr<const SoundClip>& clip, float volumeScale) {
        const bool isValid = std::isfinite(volumeScale) && volumeScale >= 0.0f && volumeScale <= 1.0f;
        ENGINE_ASSERT(isValid, "Volume scale must be between 0 and 1.");
        if (!isValid || !IsActiveAndEnabled()) {
            return;
        }
        AudioEmitterSettings emitter = m_playback.GetEmitter();
        emitter.m_position = GetTransform().GetWorldPosition();
        GetServices().GetAudioSystem().PlayOneShot(clip, m_bus, m_playback.GetVolume() * volumeScale, m_playback.GetPitch(), m_playback.IsSpatial() ? &emitter : nullptr);
    }

    void AudioSource::OnStart() {
        m_hasStarted = true;
        if (m_isPlayOnStart) {
            Play();
        }
    }

    void AudioSource::OnEnable() {
        // OnStart の前に動き始めたとき（止めて付けた物を OnStart の前に有効にした）は、OnStart で鳴らすので、ここでは鳴らさない（2 回鳴らさない）
        if (m_isPlayOnStart && m_hasStarted) {
            Play();
        }
    }

    void AudioSource::OnDisable() { m_playback.Stop(); }

    void AudioSource::LateUpdate([[maybe_unused]] float deltaTime) {
        if (m_playback.IsSpatial()) {
            UpdateEmitterPosition();
        }
    }

    void AudioSource::OnDestroy() { m_playback.Reset(); }

    void AudioSource::RebuildPlayback() {
        // 声は音の形式とバスで決まるので、作り直す（音量、高さ、ループ、3D の設定は AudioPlayback が覚えている。
        // 音が無いか、音の機器が無ければ、声の無いまま（鳴らす口が何もしない））。鳴っていたら、作り直した声で頭から鳴らし直す
        const bool wasPlaying = m_playback.IsPlaying();
        m_playback.Initialize(GetServices().GetAudioSystem(), m_clip, m_bus);
        if (m_playback.IsSpatial()) {
            UpdateEmitterPosition();
        }
        if (wasPlaying) {
            Play();
        }
    }

    void AudioSource::UpdateEmitterPosition() { m_playback.SetEmitterPosition(GetTransform().GetWorldPosition()); }

#if ENGINE_DEBUG_TOOLS
    void AudioSource::OnDebugGui(IDebugGui& gui) {
        const DebugLanguage language = gui.GetLanguage();
        if (m_clip == nullptr) {
            gui.ShowText(SelectDebugText(language, "音: 無し", "Clip: none"));
        }
        else {
            const SoundFormat& format = m_clip->GetFormat();
            const bool isJapanese = language == DebugLanguage::Japanese;
            const std::string clipText = isJapanese
                ? std::format("音: {}（{:.2f} 秒、{} Hz、{}）", m_clip->GetName(), m_clip->GetDuration(), format.m_sampleRate, format.m_channelCount == 1 ? "モノラル" : "ステレオ")
                : std::format("Clip: {} ({:.2f} s, {} Hz, {})", m_clip->GetName(), m_clip->GetDuration(), format.m_sampleRate, format.m_channelCount == 1 ? "mono" : "stereo");
            gui.ShowText(clipText.c_str());
        }
        bool isPlaying = m_playback.IsPlaying();
        if (gui.Edit(SelectDebugText(language, "再生中###Playing", "Playing"), isPlaying)) {
            if (isPlaying) {
                Play();
            }
            else {
                Stop();
            }
        }
        float volume = m_playback.GetVolume();
        if (gui.Edit(SelectDebugText(language, "音量###Volume", "Volume"), volume, kVolumeDragSpeed, 0.0f, 1.0f)) {
            SetVolume(volume);
        }
        float pitch = m_playback.GetPitch();
        if (gui.Edit(SelectDebugText(language, "高さ###Pitch", "Pitch"), pitch, kPitchDragSpeed, kMinPitch, kMaxPitch)) {
            SetPitch(pitch);
        }
        bool isLooping = m_playback.IsLooping();
        if (gui.Edit(SelectDebugText(language, "ループ###Loop", "Loop"), isLooping)) {
            SetLooping(isLooping);
        }
        gui.Edit(SelectDebugText(language, "OnStart で鳴らす###Play on start", "Play on start"), m_isPlayOnStart);
        int busIndex = static_cast<int>(m_bus);
        if (gui.EditChoice(SelectDebugText(language, "バス###Bus", "Bus"), busIndex, kBusNames)) {
            SetBus(static_cast<AudioBus>(busIndex));
        }
        bool isSpatial = m_playback.IsSpatial();
        if (gui.Edit(SelectDebugText(language, "3D###Spatial", "Spatial"), isSpatial)) {
            SetSpatial(isSpatial);
        }
        // 近い距離は遠い距離より小さく、遠い距離は近い距離より大きい範囲で直す。欄の範囲はコードで置いた値によっては外れる（範囲の外の
        // 値を打てる）ので、セッターに渡す前にも確かめる（セッターのアサートに当たらない）
        const float minDistance = GetMinDistance();
        const float maxDistance = GetMaxDistance();
        float editedMin = minDistance;
        if (gui.Edit(SelectDebugText(language, "近い距離###Min distance", "Min distance"), editedMin, kDistanceDragSpeed, kMinDistanceLimit, maxDistance - kDistanceGap)) {
            if (std::isfinite(editedMin) && editedMin > 0.0f && editedMin < maxDistance) {
                SetDistanceRange(editedMin, maxDistance);
            }
        }
        float editedMax = maxDistance;
        if (gui.Edit(SelectDebugText(language, "遠い距離###Max distance", "Max distance"), editedMax, kDistanceDragSpeed, minDistance + kDistanceGap, kMaxDistanceLimit)) {
            if (std::isfinite(editedMax) && editedMax > minDistance) {
                SetDistanceRange(minDistance, editedMax);
            }
        }
    }

    DebugCode AudioSource::BuildDebugCode() const {
        DebugCode code;
        code.m_calls = {
            std::string("SetBus(Engine::AudioBus::") + kBusNames[static_cast<std::size_t>(m_bus)] + ")",
            "SetVolume(" + ToCodeLiteral(m_playback.GetVolume()) + ")",
            "SetPitch(" + ToCodeLiteral(m_playback.GetPitch()) + ")",
            "SetLooping(" + ToCodeLiteral(m_playback.IsLooping()) + ")",
            "SetPlayOnStart(" + ToCodeLiteral(m_isPlayOnStart) + ")",
            "SetSpatial(" + ToCodeLiteral(m_playback.IsSpatial()) + ")",
            "SetDistanceRange(" + ToCodeLiteral(GetMinDistance()) + ", " + ToCodeLiteral(GetMaxDistance()) + ")",
        };
        if (m_clip != nullptr) {
            code.m_comments.push_back(std::format("音 = {}（SetClip(GetServices().GetAssetManager().LoadSound(\"{}\")) で付ける）", m_clip->GetName(), m_clip->GetName()));
        }
        return code;
    }
#endif
} // namespace Engine
