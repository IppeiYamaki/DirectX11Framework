#pragma once

#include <string_view>

namespace Engine {
    /// @brief ログの重大度。
    enum class LogLevel {
        Info,
        Warn,
        Error,
    };

    /// @brief ログを出力する static なクラス（static な状態を持つのは Time と Logger だけ。FW-ARC-006）。
    /// @note  呼び出すときは ENGINE_LOG_INFO などのマクロを使い、発生元の関数名を自動で入れる（CPP-ERR-002）。
    class Logger final {
    public:
        Logger() = delete;

        /// @brief 1 行を出力する。
        /// @param level   重大度
        /// @param origin  発生元（Class::Function）
        /// @param message 文言（英語。UTF-8）
        static void Write(LogLevel level, std::string_view origin, std::string_view message);
    };
} // namespace Engine

#define ENGINE_LOG_INFO(message) ::Engine::Logger::Write(::Engine::LogLevel::Info, __FUNCTION__, (message))
#define ENGINE_LOG_WARN(message) ::Engine::Logger::Write(::Engine::LogLevel::Warn, __FUNCTION__, (message))
#define ENGINE_LOG_ERROR(message) ::Engine::Logger::Write(::Engine::LogLevel::Error, __FUNCTION__, (message))
