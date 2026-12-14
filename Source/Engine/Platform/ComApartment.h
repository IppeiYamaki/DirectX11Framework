#pragma once

namespace Engine {
    /// @brief このスレッドで COM を使えるようにする（STA。日本語入力の仕組み TSF が STA を要るため）。WIC で画像を読むのに要る。
    /// @note  Application が持ち、Initialize の最初に初期化して、Finalize の最後に終える（COM のオブジェクトを手放した後）。
    ///        別の種類（MTA）で初期化済みなら、それをそのまま使い、終えない。初期化したスレッドで Finalize を呼ぶ。
    class ComApartment final {
    public:
        ComApartment() = default;
        ~ComApartment();
        ComApartment(const ComApartment&) = delete;
        ComApartment& operator=(const ComApartment&) = delete;

        /// @brief CoInitializeEx（STA）を呼ぶ。初期化済みなら何もせず true。
        /// @return COM を使えるようになったら true（S_OK、S_FALSE、RPC_E_CHANGED_MODE）。ほかの失敗は Error を出して false
        [[nodiscard]] bool Initialize();

        /// @brief Initialize が初期化したとき（S_OK と S_FALSE）だけ CoUninitialize を呼ぶ。何度呼んでもよい。
        void Finalize();

    private:
        bool m_isInitialized = false;      ///< Initialize が成功したか
        bool m_shouldUninitialize = false; ///< CoUninitialize を呼ぶか
    };
} // namespace Engine
