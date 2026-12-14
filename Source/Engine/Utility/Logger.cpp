#include "Engine/Utility/Logger.h"

#include <string>

#include <Windows.h>

namespace Engine {
    namespace {
        /// @brief 重大度をログの接頭辞に変える。
        std::string_view ToPrefix(LogLevel level) {
            switch (level) {
            case LogLevel::Info:  return "[Info] ";
            case LogLevel::Warn:  return "[Warn] ";
            case LogLevel::Error: return "[Error] ";
            }
            return "[?] ";
        }

        /// @brief UTF-8 の文字列を、OutputDebugStringW に渡すためにワイド文字列へ変換する。
        std::wstring Utf8ToWide(std::string_view text) {
            if (text.empty()) {
                return {};
            }
            const int length = ::MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0);
            std::wstring result(static_cast<std::size_t>(length), L'\0');
            ::MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), result.data(), length);
            return result;
        }
    } // namespace

    void Logger::Write(LogLevel level, std::string_view origin, std::string_view message) {
        std::string line;
        line.reserve(origin.size() + message.size() + 16);
        line += ToPrefix(level);
        line += origin;
        line += ": ";
        line += message;
        line += '\n';
        ::OutputDebugStringW(Utf8ToWide(line).c_str());
    }
} // namespace Engine
