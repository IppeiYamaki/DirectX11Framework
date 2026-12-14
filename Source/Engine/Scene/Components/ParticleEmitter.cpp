#include "Engine/Scene/Components/ParticleEmitter.h"

#include <algorithm>
#include <cmath>

#include "Engine/Render/RenderQueue.h"
#include "Engine/Scene/Transform.h"
#include "Engine/Utility/Assert.h"
#include "Engine/Utility/Math/FiniteChecks.h"
#include "Engine/Utility/Math/MathConstants.h"
#include "Engine/Utility/Math/Quaternion.h"

#if ENGINE_DEBUG_TOOLS
#include <array>
#include <string>

#include "Engine/Scene/DebugCode.h"
#include "Engine/Scene/IDebugGui.h"
#include "Engine/Utility/CodeLiteral.h"
#include "Engine/Utility/DebugLanguage.h"

namespace {
    /// @brief 混ぜ方の名前（コードの識別子なので訳さない。ParticleBlendMode の順）。
    constexpr std::array<const char*, 2> kBlendModeNames = { "Additive", "AlphaBlend" };
    static_assert(static_cast<int>(Engine::ParticleBlendMode::Additive) == 0 && static_cast<int>(Engine::ParticleBlendMode::AlphaBlend) == 1, "kBlendModeNames must follow the order of ParticleBlendMode.");

    /// @brief デバッグの窓の欄の範囲と速さ。寿命は 0 より大きくないとセッターがアサートで止まるので、範囲の下を 0 にしない。
    constexpr float kMaxEmissionRate = 10000.0f;
    constexpr float kMinLifetime = 0.01f;
    constexpr float kMaxLifetime = 60.0f;
    constexpr float kMaxSpeed = 100.0f;
    constexpr float kMaxRadius = 100.0f;
    constexpr float kMaxDamping = 100.0f;
    constexpr float kMaxSize = 100.0f;
    constexpr float kDragSpeed = 0.01f;
} // namespace
#endif

namespace Engine {
    namespace {
        /// @brief PCG32 の増分（奇数。1 つの列だけを使う）。
        constexpr std::uint64_t kRandomIncrement = 1442695040888963407ull;
        constexpr std::uint64_t kRandomMultiplier = 6364136223846793005ull;

        /// @brief 幅 [min, max] の中の値（u は 0 以上 1 未満）。
        [[nodiscard]] float Between(float min, float max, float u) { return min + (max - min) * u; }
    } // namespace

    ParticleEmitter::ParticleEmitter() {
        SetSeed(m_seed);
        // 描く値の列の場所が、Emit で動かないように、最大の数の分を取っておく
        m_instances.reserve(m_maxParticles);
    }

    ParticleEmitter::~ParticleEmitter() = default;

    void ParticleEmitter::SetEmissionRate(float particlesPerSecond) {
        const bool isValid = particlesPerSecond >= 0.0f && std::isfinite(particlesPerSecond);
        ENGINE_ASSERT(isValid, "Emission rate must be finite and not negative.");
        if (isValid) {
            m_emissionRate = particlesPerSecond;
        }
    }

    void ParticleEmitter::SetLifetime(float minSeconds, float maxSeconds) {
        // 寿命 0 の粒は年の割合（年 ÷ 寿命）が作れないので受け付けない
        const bool isValid = minSeconds > 0.0f && minSeconds <= maxSeconds && std::isfinite(maxSeconds);
        ENGINE_ASSERT(isValid, "Lifetime must be finite and 0 < min <= max.");
        if (isValid) {
            m_minLifetime = minSeconds;
            m_maxLifetime = maxSeconds;
        }
    }

    void ParticleEmitter::SetSpeed(float minSpeed, float maxSpeed) {
        const bool isValid = minSpeed >= 0.0f && minSpeed <= maxSpeed && std::isfinite(maxSpeed);
        ENGINE_ASSERT(isValid, "Speed must be finite and 0 <= min <= max.");
        if (isValid) {
            m_minSpeed = minSpeed;
            m_maxSpeed = maxSpeed;
        }
    }

    void ParticleEmitter::SetConeAngle(float radians) {
        const bool isValid = radians >= 0.0f && radians <= Math::kPi;
        ENGINE_ASSERT(isValid, "Cone angle must be in [0, pi].");
        if (isValid) {
            m_coneAngle = radians;
        }
    }

    void ParticleEmitter::SetSpawnRadius(float radius) {
        const bool isValid = radius >= 0.0f && std::isfinite(radius);
        ENGINE_ASSERT(isValid, "Spawn radius must be finite and not negative.");
        if (isValid) {
            m_spawnRadius = radius;
        }
    }

    void ParticleEmitter::SetAcceleration(const Vector3& acceleration) {
        const bool isValid = IsFinite(acceleration);
        ENGINE_ASSERT(isValid, "Acceleration must be finite.");
        if (isValid) {
            m_acceleration = acceleration;
        }
    }

    void ParticleEmitter::SetDamping(float damping) {
        const bool isValid = damping >= 0.0f && std::isfinite(damping);
        ENGINE_ASSERT(isValid, "Damping must be finite and not negative.");
        if (isValid) {
            m_damping = damping;
        }
    }

    void ParticleEmitter::SetStartSize(float size) {
        const bool isValid = size >= 0.0f && std::isfinite(size);
        ENGINE_ASSERT(isValid, "Particle size must be finite and not negative.");
        if (isValid) {
            m_startSize = size;
        }
    }

    void ParticleEmitter::SetEndSize(float size) {
        const bool isValid = size >= 0.0f && std::isfinite(size);
        ENGINE_ASSERT(isValid, "Particle size must be finite and not negative.");
        if (isValid) {
            m_endSize = size;
        }
    }

    void ParticleEmitter::SetStartColor(const Vector4& color) {
        const bool isValid = IsFinite(color);
        ENGINE_ASSERT(isValid, "Particle color must be finite.");
        if (isValid) {
            m_startColor = color;
        }
    }

    void ParticleEmitter::SetEndColor(const Vector4& color) {
        const bool isValid = IsFinite(color);
        ENGINE_ASSERT(isValid, "Particle color must be finite.");
        if (isValid) {
            m_endColor = color;
        }
    }

    void ParticleEmitter::SetMaxParticles(std::uint32_t maxParticles) {
        const bool isValid = maxParticles >= 1 && maxParticles <= kMaxParticleLimit;
        ENGINE_ASSERT(isValid, "Max particles must be in [1, kMaxParticleLimit].");
        if (!isValid) {
            return;
        }
        m_maxParticles = maxParticles;
        m_particles.reserve(maxParticles);
        m_instances.reserve(maxParticles);
        // 減らしたら、列の後ろの粒から消す
        if (m_particles.size() > maxParticles) {
            m_particles.resize(maxParticles);
            RebuildInstances();
        }
    }

    void ParticleEmitter::SetSeed(std::uint32_t seed) {
        m_seed = seed;
        // PCG32 の種の入れ方（状態を 0 から 1 歩進め、種を足して、もう 1 歩進める）
        m_randomState = 0;
        static_cast<void>(NextRandom());
        m_randomState += seed;
        static_cast<void>(NextRandom());
    }

    void ParticleEmitter::Stop() {
        m_isPlaying = false;
        m_emissionAccumulator = 0.0f;
    }

    void ParticleEmitter::Emit(std::uint32_t count) {
        Spawn(count);
        RebuildInstances();
    }

    void ParticleEmitter::Clear() {
        m_particles.clear();
        m_instances.clear();
        m_emissionAccumulator = 0.0f;
    }

    void ParticleEmitter::Submit(RenderQueue& queue) const {
        if (m_instances.empty()) {
            return;
        }
        ParticleItem item;
        item.m_particles = m_instances;
        item.m_texture = m_texture.get();
        item.m_blendMode = m_blendMode;
        item.m_origin = GetTransform().GetWorldPosition();
        item.m_layer = m_layer;
        item.m_orderInLayer = m_orderInLayer;
        queue.SubmitParticles(item);
    }

    void ParticleEmitter::LateUpdate(float deltaTime) {
        // 粒を進める。寿命を越えた粒は、後ろの粒と入れ替えて消す（順は保たない）
        const float dampingFactor = 1.0f / (1.0f + m_damping * deltaTime);
        for (std::size_t i = 0; i < m_particles.size();) {
            Particle& particle = m_particles[i];
            particle.m_age += deltaTime;
            if (particle.m_age >= particle.m_lifetime) {
                particle = m_particles.back();
                m_particles.pop_back();
                continue;
            }
            particle.m_velocity = (particle.m_velocity + m_acceleration * deltaTime) * dampingFactor;
            particle.m_position += particle.m_velocity * deltaTime;
            ++i;
        }

        // 毎秒の数で出す（端数はためて、次のフレームに出す）。出した粒は、このフレームには進めない（出した所に描く）
        if (m_isPlaying) {
            m_emissionAccumulator += m_emissionRate * deltaTime;
            const float whole = std::floor(m_emissionAccumulator);
            m_emissionAccumulator -= whole;
            Spawn(static_cast<std::uint32_t>(std::min(whole, static_cast<float>(kMaxParticleLimit))));
        }
        RebuildInstances();
    }

    void ParticleEmitter::OnDisable() { Clear(); }

    void ParticleEmitter::Spawn(std::uint32_t count) {
        const std::size_t room = m_maxParticles > m_particles.size() ? m_maxParticles - m_particles.size() : 0;
        const std::size_t spawnCount = std::min<std::size_t>(count, room);
        if (spawnCount == 0) {
            return;
        }
        const Transform& transform = GetTransform();
        const Vector3 origin = transform.GetWorldPosition();
        const Quaternion rotation = transform.GetWorldRotation();
        const float cosCone = std::cos(m_coneAngle);
        for (std::size_t n = 0; n < spawnCount; ++n) {
            Particle particle;
            // 出す所: 球の中の一様な点（箱の中の点を選び、球の外なら選び直す。16 回で入らなければ中心）
            if (m_spawnRadius > 0.0f) {
                for (int attempt = 0; attempt < 16; ++attempt) {
                    const Vector3 candidate(NextRandom() * 2.0f - 1.0f, NextRandom() * 2.0f - 1.0f, NextRandom() * 2.0f - 1.0f);
                    if (candidate.LengthSquared() <= 1.0f) {
                        particle.m_position = candidate * m_spawnRadius;
                        break;
                    }
                }
            }
            particle.m_position += origin;
            // 向き: 局所の +Y の周りの円錐の中の一様な向き（球の帽子の上の一様な点。cos の幅 [cos(半角), 1] で選ぶ）
            const float cosTheta = Between(1.0f, cosCone, NextRandom());
            const float sinTheta = std::sqrt(std::max(0.0f, 1.0f - cosTheta * cosTheta));
            const float phi = NextRandom() * 2.0f * Math::kPi;
            const Vector3 localDirection(sinTheta * std::cos(phi), cosTheta, sinTheta * std::sin(phi));
            const float speed = Between(m_minSpeed, m_maxSpeed, NextRandom());
            particle.m_velocity = rotation.Rotate(localDirection) * speed;
            particle.m_lifetime = Between(m_minLifetime, m_maxLifetime, NextRandom());
            m_particles.push_back(particle);
        }
    }

    void ParticleEmitter::RebuildInstances() {
        m_instances.resize(m_particles.size());
        for (std::size_t i = 0; i < m_particles.size(); ++i) {
            const Particle& particle = m_particles[i];
            const float t = std::clamp(particle.m_age / particle.m_lifetime, 0.0f, 1.0f);
            ParticleInstance& instance = m_instances[i];
            instance.m_position = particle.m_position;
            instance.m_size = m_startSize + (m_endSize - m_startSize) * t;
            instance.m_color = m_startColor + (m_endColor - m_startColor) * t;
        }
    }

    float ParticleEmitter::NextRandom() {
        const std::uint64_t old = m_randomState;
        m_randomState = old * kRandomMultiplier + kRandomIncrement;
        const std::uint32_t xorShifted = static_cast<std::uint32_t>(((old >> 18u) ^ old) >> 27u);
        const std::uint32_t rotation = static_cast<std::uint32_t>(old >> 59u);
        const std::uint32_t value = (xorShifted >> rotation) | (xorShifted << ((0u - rotation) & 31u));
        // 上位 24 ビットを [0, 1) の float にする（float の仮数に収まるので、1 にならない）
        return static_cast<float>(value >> 8) * (1.0f / 16777216.0f);
    }

#if ENGINE_DEBUG_TOOLS
    void ParticleEmitter::OnDebugGui(IDebugGui& gui) {
        const DebugLanguage language = gui.GetLanguage();
        // 写しを欄に渡し、変わったときだけセッターを通す（セッターの確かめを通すため）
        bool isPlaying = m_isPlaying;
        if (gui.Edit(SelectDebugText(language, "再生中###Playing", "Playing"), isPlaying)) {
            if (isPlaying) {
                Play();
            }
            else {
                Stop();
            }
        }
        gui.ShowValue(SelectDebugText(language, "粒の数###Particle count", "Particle count"), static_cast<int>(m_particles.size()));
        float emissionRate = m_emissionRate;
        if (gui.Edit(SelectDebugText(language, "毎秒の数###Emission rate", "Emission rate"), emissionRate, 0.1f, 0.0f, kMaxEmissionRate)) {
            SetEmissionRate(emissionRate);
        }
        // 幅の欄の範囲は、相手の値で抑える。下と上が同じ値のときは欄が範囲を効かせない（下 < 上のときだけ）ので、セッターに渡す前にも、
        // 相手の値と欄の範囲で抑える（下が上を越えると、セッターのアサートで止まる）
        float minLifetime = m_minLifetime;
        if (gui.Edit(SelectDebugText(language, "寿命の下###Min lifetime", "Min lifetime"), minLifetime, kDragSpeed, kMinLifetime, m_maxLifetime)) {
            SetLifetime(std::clamp(minLifetime, std::min(kMinLifetime, m_maxLifetime), m_maxLifetime), m_maxLifetime);
        }
        float maxLifetime = m_maxLifetime;
        if (gui.Edit(SelectDebugText(language, "寿命の上###Max lifetime", "Max lifetime"), maxLifetime, kDragSpeed, m_minLifetime, kMaxLifetime)) {
            SetLifetime(m_minLifetime, std::clamp(maxLifetime, m_minLifetime, std::max(kMaxLifetime, m_minLifetime)));
        }
        float minSpeed = m_minSpeed;
        if (gui.Edit(SelectDebugText(language, "速さの下###Min speed", "Min speed"), minSpeed, kDragSpeed, 0.0f, m_maxSpeed)) {
            SetSpeed(std::clamp(minSpeed, 0.0f, m_maxSpeed), m_maxSpeed);
        }
        float maxSpeed = m_maxSpeed;
        if (gui.Edit(SelectDebugText(language, "速さの上###Max speed", "Max speed"), maxSpeed, kDragSpeed, m_minSpeed, kMaxSpeed)) {
            SetSpeed(m_minSpeed, std::clamp(maxSpeed, m_minSpeed, std::max(kMaxSpeed, m_minSpeed)));
        }
        float coneAngle = m_coneAngle;
        if (gui.EditAngle(SelectDebugText(language, "円錐の角###Cone angle", "Cone angle"), coneAngle, 0.5f, 0.0f, 180.0f)) {
            SetConeAngle(coneAngle);
        }
        float spawnRadius = m_spawnRadius;
        if (gui.Edit(SelectDebugText(language, "出す所の半径###Spawn radius", "Spawn radius"), spawnRadius, kDragSpeed, 0.0f, kMaxRadius)) {
            SetSpawnRadius(spawnRadius);
        }
        Vector3 acceleration = m_acceleration;
        if (gui.Edit(SelectDebugText(language, "加速度###Acceleration", "Acceleration"), acceleration)) {
            SetAcceleration(acceleration);
        }
        float damping = m_damping;
        if (gui.Edit(SelectDebugText(language, "減衰###Damping", "Damping"), damping, kDragSpeed, 0.0f, kMaxDamping)) {
            SetDamping(damping);
        }
        float startSize = m_startSize;
        if (gui.Edit(SelectDebugText(language, "始めの大きさ###Start size", "Start size"), startSize, kDragSpeed, 0.0f, kMaxSize)) {
            SetStartSize(startSize);
        }
        float endSize = m_endSize;
        if (gui.Edit(SelectDebugText(language, "終わりの大きさ###End size", "End size"), endSize, kDragSpeed, 0.0f, kMaxSize)) {
            SetEndSize(endSize);
        }
        // 色の欄は RGB だけを直すので、A は別の欄で直す（RGB は欄で 0〜1 に収まる。1 を超える色はコードで入れる）
        Vector4 startColor = m_startColor;
        if (gui.EditColor(SelectDebugText(language, "始めの色###Start color", "Start color"), startColor)) {
            SetStartColor(startColor);
        }
        float startAlpha = m_startColor.w;
        if (gui.Edit(SelectDebugText(language, "始めのアルファ###Start alpha", "Start alpha"), startAlpha, kDragSpeed, 0.0f, 1.0f)) {
            SetStartColor(Vector4(m_startColor.x, m_startColor.y, m_startColor.z, startAlpha));
        }
        Vector4 endColor = m_endColor;
        if (gui.EditColor(SelectDebugText(language, "終わりの色###End color", "End color"), endColor)) {
            SetEndColor(endColor);
        }
        float endAlpha = m_endColor.w;
        if (gui.Edit(SelectDebugText(language, "終わりのアルファ###End alpha", "End alpha"), endAlpha, kDragSpeed, 0.0f, 1.0f)) {
            SetEndColor(Vector4(m_endColor.x, m_endColor.y, m_endColor.z, endAlpha));
        }
        int blendMode = static_cast<int>(m_blendMode);
        if (gui.EditChoice(SelectDebugText(language, "混ぜ方###Blend mode", "Blend mode"), blendMode, kBlendModeNames)) {
            SetBlendMode(static_cast<ParticleBlendMode>(blendMode));
        }
    }

    DebugCode ParticleEmitter::BuildDebugCode() const {
        DebugCode code;
        code.m_calls = {
            "SetEmissionRate(" + ToCodeLiteral(m_emissionRate) + ")",
            "SetLifetime(" + ToCodeLiteral(m_minLifetime) + ", " + ToCodeLiteral(m_maxLifetime) + ")",
            "SetSpeed(" + ToCodeLiteral(m_minSpeed) + ", " + ToCodeLiteral(m_maxSpeed) + ")",
            "SetConeAngle(" + ToAngleCodeLiteral(m_coneAngle) + ")",
            "SetSpawnRadius(" + ToCodeLiteral(m_spawnRadius) + ")",
            "SetAcceleration(" + ToCodeLiteral(m_acceleration) + ")",
            "SetDamping(" + ToCodeLiteral(m_damping) + ")",
            "SetStartSize(" + ToCodeLiteral(m_startSize) + ")",
            "SetEndSize(" + ToCodeLiteral(m_endSize) + ")",
            "SetStartColor(" + ToCodeLiteral(m_startColor) + ")",
            "SetEndColor(" + ToCodeLiteral(m_endColor) + ")",
            std::string("SetBlendMode(Engine::ParticleBlendMode::") + kBlendModeNames[static_cast<std::size_t>(m_blendMode)] + ")",
            "SetMaxParticles(" + ToCodeLiteral(m_maxParticles) + ")",
            "SetSeed(" + ToCodeLiteral(m_seed) + ")",
        };
        // 再生中かは、その瞬間の状態なので、コメントにして出す
        if (!m_isPlaying) {
            code.m_snapshotCalls = { "Stop()" };
        }
        if (m_texture != nullptr) {
            code.m_comments = { "粒のテクスチャ（SetTexture）は、読み込んだ物を渡す" };
        }
        return code;
    }
#endif
} // namespace Engine
