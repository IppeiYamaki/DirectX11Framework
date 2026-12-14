#include "Engine/Graphics/ShaderCompiler.h"

#if ENGINE_DEBUG_TOOLS

#include <format>
#include <limits>
#include <string_view>
#include <system_error>

#include <Windows.h>
#include <d3d11shader.h>
#include <d3dcompiler.h>
#include <wrl/client.h>

#include "Engine/Utility/Logger.h"
#include "Engine/Utility/StringConvert.h"

// 実行時のコンパイル（D3DCompileFromFile）とリフレクション（D3DReflect）は d3dcompiler を使う（DX11-HLSL-015）。ENGINE_DEBUG_TOOLS の中だけに書くので、
// Release の exe は D3DCOMPILER_47.dll を読み込まない。IID は __uuidof で渡すので、dxguid.lib はリンクしない
#pragma comment(lib, "d3dcompiler.lib")

namespace Engine {
    namespace {
        /// @brief Debug の FxCompile（/Zi /Od。VS の既定で、vcxproj には書いていない）と同じ旗。命令がビルドの .cso と同じになる。
        ///        最適化ありで ENGINE_DEBUG_TOOLS の構成を足したら、ここもその構成の旗に合わせる。/WX に当たる旗は付けない（ビルドに無いので、
        ///        ビルドで通る物が読み直しで落ちないように）。
        constexpr UINT kShaderCompileFlags = D3DCOMPILE_DEBUG | D3DCOMPILE_SKIP_OPTIMIZATION;

        /// @brief 署名の要素が SV_ でない（システムの値でない）ときの ShaderSignatureElementShape::m_systemValueType。
        constexpr std::uint32_t kNotSystemValue = static_cast<std::uint32_t>(D3D_NAME_UNDEFINED);

        /// @brief 資源の印のうち、比べる物（比べるサンプラーか）。テクスチャの成分の数は、読む成分を減らしても C++ の側は変わらないので見ない。
        ///        ほかの印は使い方で変わることがあるので見ない。
        constexpr std::uint32_t kComparedResourceFlags = static_cast<std::uint32_t>(D3D_SIF_COMPARISON_SAMPLER);

        /// @brief システムのコードページの文字列（コンパイラーの誤りの文）を UTF-8 にする（化けないように、wide を通す）。
        [[nodiscard]] std::string AnsiToUtf8(std::string_view text) {
            if (text.empty() || text.size() > static_cast<std::size_t>(std::numeric_limits<int>::max())) {
                return std::string();
            }
            const int length = static_cast<int>(text.size());
            const int wideLength = ::MultiByteToWideChar(CP_ACP, 0, text.data(), length, nullptr, 0);
            if (wideLength <= 0) {
                return std::string();
            }
            std::wstring wide(static_cast<std::size_t>(wideLength), L'\0');
            if (::MultiByteToWideChar(CP_ACP, 0, text.data(), length, wide.data(), wideLength) != wideLength) {
                return std::string();
            }
            return WideToUtf8(wide);
        }

        /// @brief include の中の誤りの行は「Common.hlsli(行,列): …」の形でフォルダが付かないので、主のファイルのフォルダを前に付ける
        ///        （どのファイルの誤りかが、ログと窓で分かるように）。行の頭がパスでない行（「compilation failed; …」など）は、そのまま返す。
        [[nodiscard]] std::string PrefixIncludedFileFolder(const std::string& line, const std::filesystem::path& sourceFolder) {
            const std::size_t paren = line.find('(');
            if (paren == 0 || paren == std::string::npos) {
                return line;
            }
            const std::string_view head(line.data(), paren);
            // 絶対パス（主のファイル）と、空白を含む文（パスでない行）は、そのまま
            if (head.find(':') != std::string_view::npos || head.front() == '\\' || head.front() == '/' || head.find(' ') != std::string_view::npos) {
                return line;
            }
            const std::optional<std::filesystem::path> fileName = TryUtf8ToPath(head);
            if (!fileName) {
                return line;
            }
            return PathToUtf8(sourceFolder / *fileName) + line.substr(paren);
        }

        /// @brief 誤りの blob を行に分けて、output に足す（成功したコンパイルの行は、全部警告として扱う）。
        void AppendCompileMessages(ID3DBlob* messages, bool isCompiled, const std::filesystem::path& sourcePath, ShaderCompileOutput& output) {
            const char* text = static_cast<const char*>(messages->GetBufferPointer());
            std::string_view all(text, messages->GetBufferSize());
            // 終わりの NUL を除く
            while (!all.empty() && all.back() == '\0') {
                all.remove_suffix(1);
            }
            const std::filesystem::path sourceFolder = sourcePath.parent_path();
            std::size_t start = 0;
            while (start < all.size()) {
                std::size_t end = all.find('\n', start);
                if (end == std::string_view::npos) {
                    end = all.size();
                }
                std::string_view line = all.substr(start, end - start);
                while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) {
                    line.remove_suffix(1);
                }
                if (!line.empty()) {
                    ShaderCompileMessage message;
                    message.m_text = PrefixIncludedFileFolder(AnsiToUtf8(line), sourceFolder);
                    message.m_isError = !isCompiled && message.m_text.find(": warning ") == std::string::npos;
                    output.m_messages.push_back(std::move(message));
                }
                start = end + 1;
            }
        }

        /// @brief 資源の種類の文字（b、t、s、u）。ログの「t3」のような番号の書き方に使う。
        [[nodiscard]] char ToRegisterLetter(std::uint32_t type) {
            switch (static_cast<D3D_SHADER_INPUT_TYPE>(type)) {
            case D3D_SIT_CBUFFER:
                return 'b';
            case D3D_SIT_SAMPLER:
                return 's';
            case D3D_SIT_UAV_RWTYPED:
            case D3D_SIT_UAV_RWSTRUCTURED:
            case D3D_SIT_UAV_RWBYTEADDRESS:
            case D3D_SIT_UAV_APPEND_STRUCTURED:
            case D3D_SIT_UAV_CONSUME_STRUCTURED:
            case D3D_SIT_UAV_RWSTRUCTURED_WITH_COUNTER:
                return 'u';
            default:
                return 't';
            }
        }

        /// @brief セマンティクスの名前を、英字の大文字小文字を区別せずに比べる（HLSL のセマンティクスは区別しない）。
        [[nodiscard]] bool IsSameSemanticName(std::string_view left, std::string_view right) {
            if (left.size() != right.size()) {
                return false;
            }
            for (std::size_t i = 0; i < left.size(); ++i) {
                const auto lower = [](char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c; };
                if (lower(left[i]) != lower(right[i])) {
                    return false;
                }
            }
            return true;
        }

        [[nodiscard]] const ShaderSignatureElementShape* FindSignatureElement(const std::vector<ShaderSignatureElementShape>& elements, const ShaderSignatureElementShape& wanted) {
            for (const ShaderSignatureElementShape& element : elements) {
                if (IsSameSemanticName(element.m_semanticName, wanted.m_semanticName) && element.m_semanticIndex == wanted.m_semanticIndex) {
                    return &element;
                }
            }
            return nullptr;
        }

        /// @brief 署名を読む（入力か出力）。
        template <typename GetParameterDesc>
        [[nodiscard]] bool TryReadSignature(UINT count, GetParameterDesc getParameterDesc, std::vector<ShaderSignatureElementShape>& outElements) {
            for (UINT i = 0; i < count; ++i) {
                D3D11_SIGNATURE_PARAMETER_DESC desc{};
                const HRESULT result = getParameterDesc(i, &desc);
                if (FAILED(result)) {
                    ENGINE_LOG_ERROR(std::format("failed: ID3D11ShaderReflection::GetInputParameterDesc / GetOutputParameterDesc (hr=0x{:08X}).", static_cast<unsigned int>(result)));
                    return false;
                }
                ShaderSignatureElementShape element;
                element.m_semanticName = desc.SemanticName != nullptr ? desc.SemanticName : "";
                element.m_semanticIndex = desc.SemanticIndex;
                element.m_register = desc.Register;
                element.m_systemValueType = static_cast<std::uint32_t>(desc.SystemValueType);
                element.m_componentType = static_cast<std::uint32_t>(desc.ComponentType);
                element.m_mask = desc.Mask;
                outElements.push_back(std::move(element));
            }
            return true;
        }
    } // namespace

    ShaderCompileOutput CompileShaderFile(const std::filesystem::path& sourcePath, ShaderStage stage) {
        ShaderCompileOutput output;
        // 主のファイルは絶対パスで渡す（相対パスだと、include を今のフォルダから探すことになる）
        std::error_code error;
        std::filesystem::path absolutePath = std::filesystem::absolute(sourcePath, error);
        if (error) {
            absolutePath = sourcePath;
        }
        Microsoft::WRL::ComPtr<ID3DBlob> code;
        Microsoft::WRL::ComPtr<ID3DBlob> messages;
        const char* target = stage == ShaderStage::Vertex ? "vs_5_0" : "ps_5_0";
        const HRESULT result = ::D3DCompileFromFile(
            absolutePath.c_str(), nullptr, D3D_COMPILE_STANDARD_FILE_INCLUDE, "main", target, kShaderCompileFlags, 0, code.GetAddressOf(), messages.GetAddressOf()
        );
        const bool isCompiled = SUCCEEDED(result) && code != nullptr && code->GetBufferSize() > 0;
        if (messages != nullptr) {
            AppendCompileMessages(messages.Get(), isCompiled, absolutePath, output);
        }
        if (!isCompiled) {
            // 誤りの文の無い失敗（ファイルが無い、開けないなど）は、API の名前と hr とパスの 1 行を誤りにする（DX11-RES-008）
            bool hasError = false;
            for (const ShaderCompileMessage& message : output.m_messages) {
                hasError = hasError || message.m_isError;
            }
            if (!hasError) {
                output.m_messages.push_back({ true, std::format("failed: D3DCompileFromFile (hr=0x{:08X}, {}).", static_cast<unsigned int>(result), PathToUtf8(absolutePath)) });
            }
            return output;
        }
        const auto* bytes = static_cast<const std::byte*>(code->GetBufferPointer());
        output.m_bytecode.assign(bytes, bytes + code->GetBufferSize());
        return output;
    }

    std::optional<ShaderInterface> TryReflectShaderInterface(std::span<const std::byte> bytecode) {
        Microsoft::WRL::ComPtr<ID3D11ShaderReflection> reflection;
        HRESULT result = ::D3DReflect(bytecode.data(), bytecode.size(), IID_PPV_ARGS(reflection.GetAddressOf()));
        if (FAILED(result)) {
            ENGINE_LOG_ERROR(std::format("failed: D3DReflect (hr=0x{:08X}).", static_cast<unsigned int>(result)));
            return std::nullopt;
        }
        D3D11_SHADER_DESC shaderDesc{};
        result = reflection->GetDesc(&shaderDesc);
        if (FAILED(result)) {
            ENGINE_LOG_ERROR(std::format("failed: ID3D11ShaderReflection::GetDesc (hr=0x{:08X}).", static_cast<unsigned int>(result)));
            return std::nullopt;
        }

        ShaderInterface shape;
        for (UINT i = 0; i < shaderDesc.ConstantBuffers; ++i) {
            ID3D11ShaderReflectionConstantBuffer* constantBuffer = reflection->GetConstantBufferByIndex(i);
            D3D11_SHADER_BUFFER_DESC bufferDesc{};
            result = constantBuffer->GetDesc(&bufferDesc);
            if (FAILED(result)) {
                ENGINE_LOG_ERROR(std::format("failed: ID3D11ShaderReflectionConstantBuffer::GetDesc (hr=0x{:08X}).", static_cast<unsigned int>(result)));
                return std::nullopt;
            }
            ShaderConstantBufferShape bufferShape;
            bufferShape.m_name = bufferDesc.Name != nullptr ? bufferDesc.Name : "";
            bufferShape.m_type = static_cast<std::uint32_t>(bufferDesc.Type);
            bufferShape.m_size = bufferDesc.Size;
            for (UINT v = 0; v < bufferDesc.Variables; ++v) {
                ID3D11ShaderReflectionVariable* variable = constantBuffer->GetVariableByIndex(v);
                D3D11_SHADER_VARIABLE_DESC variableDesc{};
                result = variable->GetDesc(&variableDesc);
                if (FAILED(result)) {
                    ENGINE_LOG_ERROR(std::format("failed: ID3D11ShaderReflectionVariable::GetDesc (hr=0x{:08X}).", static_cast<unsigned int>(result)));
                    return std::nullopt;
                }
                D3D11_SHADER_TYPE_DESC typeDesc{};
                result = variable->GetType()->GetDesc(&typeDesc);
                if (FAILED(result)) {
                    ENGINE_LOG_ERROR(std::format("failed: ID3D11ShaderReflectionType::GetDesc (hr=0x{:08X}).", static_cast<unsigned int>(result)));
                    return std::nullopt;
                }
                ShaderVariableShape variableShape;
                variableShape.m_name = variableDesc.Name != nullptr ? variableDesc.Name : "";
                variableShape.m_offset = variableDesc.StartOffset;
                variableShape.m_size = variableDesc.Size;
                variableShape.m_class = static_cast<std::uint32_t>(typeDesc.Class);
                variableShape.m_type = static_cast<std::uint32_t>(typeDesc.Type);
                variableShape.m_rows = typeDesc.Rows;
                variableShape.m_columns = typeDesc.Columns;
                variableShape.m_elements = typeDesc.Elements;
                bufferShape.m_variables.push_back(std::move(variableShape));
            }
            shape.m_constantBuffers.push_back(std::move(bufferShape));
        }
        for (UINT i = 0; i < shaderDesc.BoundResources; ++i) {
            D3D11_SHADER_INPUT_BIND_DESC bindDesc{};
            result = reflection->GetResourceBindingDesc(i, &bindDesc);
            if (FAILED(result)) {
                ENGINE_LOG_ERROR(std::format("failed: ID3D11ShaderReflection::GetResourceBindingDesc (hr=0x{:08X}).", static_cast<unsigned int>(result)));
                return std::nullopt;
            }
            shape.m_resources.push_back({
                bindDesc.Name != nullptr ? bindDesc.Name : "",
                static_cast<std::uint32_t>(bindDesc.Type),
                bindDesc.BindPoint,
                bindDesc.BindCount,
                static_cast<std::uint32_t>(bindDesc.Dimension),
                static_cast<std::uint32_t>(bindDesc.ReturnType),
                static_cast<std::uint32_t>(bindDesc.uFlags) & kComparedResourceFlags,
            });
        }
        const bool isSignatureRead =
            TryReadSignature(shaderDesc.InputParameters, [&](UINT index, D3D11_SIGNATURE_PARAMETER_DESC* desc) { return reflection->GetInputParameterDesc(index, desc); }, shape.m_inputs) && TryReadSignature(shaderDesc.OutputParameters, [&](UINT index, D3D11_SIGNATURE_PARAMETER_DESC* desc) { return reflection->GetOutputParameterDesc(index, desc); }, shape.m_outputs);
        if (!isSignatureRead) {
            return std::nullopt;
        }
        return shape;
    }

    std::string DescribeShaderInterfaceConflict(const ShaderInterface& built, const ShaderInterface& reloaded, ShaderStage stage) {
        // 資源（cbuffer も入る）: 読み直した側の物は、起動したときの側にも同じ名前、種類、番号、数、次元、要素の型、印で無ければならない
        for (const ShaderResourceShape& resource : reloaded.m_resources) {
            const ShaderResourceShape* builtResource = nullptr;
            for (const ShaderResourceShape& candidate : built.m_resources) {
                if (candidate.m_name == resource.m_name) {
                    builtResource = &candidate;
                    break;
                }
            }
            if (builtResource == nullptr) {
                return std::format("resource {} ({}{}) is not used by the built shader", resource.m_name, ToRegisterLetter(resource.m_type), resource.m_bindPoint);
            }
            if (builtResource->m_bindPoint != resource.m_bindPoint || builtResource->m_bindCount != resource.m_bindCount) {
                return std::format("resource {}: {}{} x{} -> {}{} x{}", resource.m_name, ToRegisterLetter(builtResource->m_type), builtResource->m_bindPoint,
                    builtResource->m_bindCount, ToRegisterLetter(resource.m_type), resource.m_bindPoint, resource.m_bindCount);
            }
            if (builtResource->m_type != resource.m_type || builtResource->m_dimension != resource.m_dimension || builtResource->m_returnType != resource.m_returnType ||
                builtResource->m_flags != resource.m_flags) {
                return std::format("resource {}: the type changed (the kind, a comparison sampler or not, the dimension or the element type of a texture)", resource.m_name);
            }
        }
        // cbuffer: 両方にある物は、大きさが同じで、読み直した側の変数が全部、同じ名前、位置、大きさ、型で有ること
        for (const ShaderConstantBufferShape& buffer : reloaded.m_constantBuffers) {
            const ShaderConstantBufferShape* builtBuffer = nullptr;
            for (const ShaderConstantBufferShape& candidate : built.m_constantBuffers) {
                if (candidate.m_name == buffer.m_name) {
                    builtBuffer = &candidate;
                    break;
                }
            }
            if (builtBuffer == nullptr) {
                return std::format("cbuffer {} is not used by the built shader", buffer.m_name);
            }
            if (builtBuffer->m_type != buffer.m_type || builtBuffer->m_size != buffer.m_size) {
                return std::format("cbuffer {}: size {} -> {}", buffer.m_name, builtBuffer->m_size, buffer.m_size);
            }
            for (const ShaderVariableShape& variable : buffer.m_variables) {
                const ShaderVariableShape* builtVariable = nullptr;
                for (const ShaderVariableShape& candidate : builtBuffer->m_variables) {
                    if (candidate.m_name == variable.m_name) {
                        builtVariable = &candidate;
                        break;
                    }
                }
                if (builtVariable == nullptr) {
                    return std::format("cbuffer {}: variable {} is not in the built shader", buffer.m_name, variable.m_name);
                }
                if (builtVariable->m_offset != variable.m_offset || builtVariable->m_size != variable.m_size) {
                    return std::format("cbuffer {}: variable {} at {} ({} bytes) -> at {} ({} bytes)", buffer.m_name, variable.m_name, builtVariable->m_offset,
                        builtVariable->m_size, variable.m_offset, variable.m_size);
                }
                // 大きさの同じ型の変更（uint と float など）と、行列の向き（pragma pack_matrix）の変更も、C++ が書く値と食い違う
                if (builtVariable->m_class != variable.m_class || builtVariable->m_type != variable.m_type || builtVariable->m_rows != variable.m_rows ||
                    builtVariable->m_columns != variable.m_columns || builtVariable->m_elements != variable.m_elements) {
                    return std::format("cbuffer {}: the type of variable {} changed", buffer.m_name, variable.m_name);
                }
            }
        }
        // PS の出力（SV_TARGET の番号と成分、SV_DEPTH）: C++ が置く描く先と組になるので、起動したときの側にも同じ物で無ければならない。
        // PS の入力は VS の出力とのつなぎで決まり、C++ は受け持たないので、ここでは見ない（DescribeShaderLinkageConflict）
        if (stage == ShaderStage::Pixel) {
            for (const ShaderSignatureElementShape& output : reloaded.m_outputs) {
                const ShaderSignatureElementShape* builtOutput = FindSignatureElement(built.m_outputs, output);
                if (builtOutput == nullptr) {
                    return std::format("output {}{} is not in the built shader", output.m_semanticName, output.m_semanticIndex);
                }
                if (builtOutput->m_register != output.m_register || builtOutput->m_componentType != output.m_componentType || builtOutput->m_mask != output.m_mask) {
                    return std::format("output {}{}: register {} mask 0x{:X} -> register {} mask 0x{:X} (or its component type changed)", output.m_semanticName,
                        output.m_semanticIndex, builtOutput->m_register, builtOutput->m_mask, output.m_register, output.m_mask);
                }
            }
            return std::string();
        }
        // VS の入力（C++ の入力レイアウトの表が受け持つ）: SV_ でない要素は、起動したときの側にも同じレジスタ、成分の型、成分で無ければならない
        for (const ShaderSignatureElementShape& input : reloaded.m_inputs) {
            if (input.m_systemValueType != kNotSystemValue) {
                continue;
            }
            const ShaderSignatureElementShape* builtInput = FindSignatureElement(built.m_inputs, input);
            if (builtInput == nullptr) {
                return std::format("input {}{} is not in the built shader", input.m_semanticName, input.m_semanticIndex);
            }
            if (builtInput->m_register != input.m_register || builtInput->m_componentType != input.m_componentType || builtInput->m_mask != input.m_mask) {
                return std::format("input {}{}: register {} mask 0x{:X} -> register {} mask 0x{:X} (or its component type changed)", input.m_semanticName,
                    input.m_semanticIndex, builtInput->m_register, builtInput->m_mask, input.m_register, input.m_mask);
            }
        }
        return std::string();
    }

    std::string DescribeShaderLinkageConflict(const ShaderInterface& vertexShader, const ShaderInterface& pixelShader) {
        for (const ShaderSignatureElementShape& input : pixelShader.m_inputs) {
            // SV_Position、SV_IsFrontFace などは、VS の出力と組にならない（ラスタライザーが作る）
            if (input.m_systemValueType != kNotSystemValue) {
                continue;
            }
            const ShaderSignatureElementShape* output = FindSignatureElement(vertexShader.m_outputs, input);
            if (output == nullptr) {
                return std::format("pixel shader input {}{} is not written by the vertex shader", input.m_semanticName, input.m_semanticIndex);
            }
            if (output->m_register != input.m_register || output->m_componentType != input.m_componentType || (input.m_mask & ~output->m_mask) != 0) {
                return std::format("pixel shader input {}{} (register {} mask 0x{:X}) does not match the vertex shader output (register {} mask 0x{:X})",
                    input.m_semanticName, input.m_semanticIndex, input.m_register, input.m_mask, output->m_register, output->m_mask);
            }
        }
        return std::string();
    }
} // namespace Engine

#endif
