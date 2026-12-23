// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Barış Hamil

#include "DxbcTranslation.h"

#include "LosslessShaders.h"

#include "dxbc/dxbc_api.h"
#include "spirv/spirv_builder.h"
#include "util/util_log.h"

namespace framegen
{
    namespace
    {
        class CLosslessMapping final : public dxbc_spv::spirv::ResourceMapping
        {
        public:
            dxbc_spv::spirv::DescriptorBinding mapDescriptor( dxbc_spv::ir::ScalarType eType, uint32_t, uint32_t uRegister ) override
            {
                switch ( eType )
                {
                    case dxbc_spv::ir::ScalarType::eSampler: return { 0, k_uLosslessSamplerBinding + uRegister };
                    case dxbc_spv::ir::ScalarType::eSrv:     return { 0, k_uLosslessInputBinding + uRegister };
                    case dxbc_spv::ir::ScalarType::eUav:     return { 0, k_uLosslessOutputBinding + uRegister };
                    default:                                 return { 0, k_uLosslessUniformBinding + uRegister };
                }
            }

            uint32_t mapPushData( dxbc_spv::ir::ShaderStageMask ) override { return 0; }
        };

        // Keeps the translator's last error, which it only logs.
        class CErrorLog final : public dxbc_spv::util::Logger
        {
        public:
            void message( dxbc_spv::util::LogLevel, const char *pszMessage ) override { m_sError = pszMessage; }
            dxbc_spv::util::LogLevel getMinimumSeverity() override { return dxbc_spv::util::LogLevel::eError; }
            const std::string &Error() const { return m_sError; }

        private:
            std::string m_sError;
        };
    }

    std::optional<std::vector<uint32_t>> TranslateDxbc( std::span<const uint8_t> bytes, bool bFp16, std::string &sError )
    {
        CErrorLog log;
        dxbc_spv::ir::CompileOptions compileOptions = {};
        compileOptions.min16Options.enableFloat16 = bFp16;
        compileOptions.min16Options.enableInt16 = bFp16;
        const std::optional<dxbc_spv::ir::Builder> oBuilder = dxbc_spv::dxbc::compileShaderToLegalizedIr( bytes.data(), bytes.size(), {}, compileOptions );
        if ( !oBuilder )
        {
            sError = "Direct3D shader not translated: " + log.Error();
            return std::nullopt;
        }

        CLosslessMapping mapping;
        dxbc_spv::spirv::SpirvBuilder::Options spirvOptions = {};
        spirvOptions.includeDebugNames = false;
        dxbc_spv::spirv::SpirvBuilder builder( *oBuilder, mapping, spirvOptions );
        builder.buildSpirvBinary();
        return builder.getSpirvBinary();
    }
}
