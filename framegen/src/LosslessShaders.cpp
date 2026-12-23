// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Barış Hamil

#include "LosslessShaders.h"

#include "DxbcTranslation.h"
#include "PeResources.h"

#include <cstring>
#include <format>

namespace framegen
{
    namespace
    {
        constexpr uint32_t k_uCopyResource = 254;
        constexpr uint32_t k_uBalancedFirstResource = 257;
        constexpr uint32_t k_uPerformanceFirstResource = 280;
        // The SPIR-V twin of DXBC resource N is N + 49 (FP16) or N + 98 (FP32).
        constexpr uint32_t k_uFp16ResourceOffset = 49;
        constexpr uint32_t k_uFp32ResourceOffset = 98;

        // cb: InputOffset, FirstIter, FirstIterS, AdvancedColorKind, HdrSupport,
        // ResolutionInvScale, Timestamp, then UiThreshold in the UI mask shader.
        constexpr std::array<uint32_t, 8> k_uUniformOffsets = { 0x00, 0x08, 0x0c, 0x10, 0x14, 0x18, 0x1c, 0x20 };

        struct ShaderRow_t
        {
            const char *pszName;
            uint32_t uLocalSize;
            uint32_t uUniformMembers;
            uint32_t uSamplers;
            // Balanced, then performance.
            uint32_t uInputs[ 2 ];
            uint32_t uOutputs[ 2 ];
            spv::ImageFormat eOutputFormat;
        };

        // Spec 2.3 and the src/dst columns of section 4.
        constexpr std::array<ShaderRow_t, k_uLosslessShaderCount> k_Rows =
        { {
            { "Copy",         8,  7, 0, { 1, 1 },   { 1, 1 }, spv::ImageFormatRgba32f },
            { "LumaPyramid",  32, 7, 1, { 1, 1 },   { 7, 7 }, spv::ImageFormatR8 },
            { "Compose",      16, 7, 2, { 5, 5 },   { 1, 1 }, spv::ImageFormatUnknown },
            { "FlowEntry",    8,  7, 2, { 9, 5 },   { 3, 3 }, spv::ImageFormatRgba8 },
            { "FlowEntryB",   8,  7, 2, { 10, 6 },  { 2, 1 }, spv::ImageFormatRgba8 },
            { "FlowAFilter1", 8,  0, 1, { 3, 3 },   { 4, 2 }, spv::ImageFormatRgba8 },
            { "FlowAFilter2", 8,  0, 1, { 4, 2 },   { 4, 2 }, spv::ImageFormatRgba8 },
            { "FlowAFilter3", 8,  0, 1, { 4, 2 },   { 4, 2 }, spv::ImageFormatRgba8 },
            { "FlowAResolve", 8,  7, 2, { 6, 4 },   { 1, 1 }, spv::ImageFormatRgba16f },
            { "FlowBFilter1", 8,  0, 1, { 3, 3 },   { 4, 2 }, spv::ImageFormatRgba8 },
            { "FlowBFilter2", 8,  0, 1, { 4, 2 },   { 4, 2 }, spv::ImageFormatRgba8 },
            { "FlowBFilter3", 8,  0, 1, { 4, 2 },   { 4, 2 }, spv::ImageFormatRgba8 },
            { "FlowBResolve", 8,  7, 2, { 6, 4 },   { 1, 1 }, spv::ImageFormatRgba16f },
            { "Feature1",     8,  0, 1, { 1, 1 },   { 2, 1 }, spv::ImageFormatRgba8 },
            { "Feature2",     8,  0, 1, { 2, 1 },   { 2, 1 }, spv::ImageFormatRgba8 },
            { "Feature3",     8,  0, 1, { 2, 1 },   { 4, 2 }, spv::ImageFormatRgba8 },
            { "Feature4",     8,  0, 1, { 4, 2 },   { 4, 2 }, spv::ImageFormatRgba8 },
            { "FlowCFilter1", 8,  0, 1, { 2, 1 },   { 2, 1 }, spv::ImageFormatRgba8 },
            { "FlowCFilter2", 8,  0, 1, { 2, 1 },   { 2, 1 }, spv::ImageFormatRgba8 },
            { "FlowCFilter3", 8,  0, 1, { 2, 1 },   { 2, 1 }, spv::ImageFormatRgba8 },
            { "FlowCResolve", 8,  7, 2, { 3, 2 },   { 1, 1 }, spv::ImageFormatRgba16f },
            { "Ui1",          8,  0, 1, { 12, 6 },  { 2, 2 }, spv::ImageFormatRgba8 },
            { "Ui2",          8,  0, 1, { 2, 2 },   { 2, 2 }, spv::ImageFormatRgba8 },
            { "Ui3",          8,  0, 1, { 2, 2 },   { 2, 2 }, spv::ImageFormatRgba8 },
            { "Ui4",          8,  0, 1, { 2, 2 },   { 2, 2 }, spv::ImageFormatRgba8 },
            { "UiMask",       32, 8, 1, { 2, 2 },   { 6, 6 }, spv::ImageFormatR8 },
        } };

        bool IsShared( LosslessShader eShader )
        {
            return eShader == LosslessShader::Copy || eShader == LosslessShader::LumaPyramid || eShader == LosslessShader::Compose;
        }

        std::string OutputName( LosslessShader eShader, uint32_t uIndex )
        {
            if ( eShader == LosslessShader::LumaPyramid )
                return std::format( "Output{}", uIndex );
            if ( eShader == LosslessShader::UiMask )
                return std::format( "OutputMip{}", uIndex );
            return std::format( "Output{}", uIndex + 1 );
        }

        std::map<uint32_t, SpirvDescriptor_t> ExpectedDescriptors( LosslessShader eShader, const LosslessShaderInterface_t &iface )
        {
            std::map<uint32_t, SpirvDescriptor_t> expected;
            if ( iface.uUniformMembers )
            {
                expected[ k_uLosslessUniformBinding ] = SpirvDescriptor_t{
                    .sName = "cb",
                    .eKind = SpirvDescriptorKind::UniformBuffer,
                    .uMemberOffsets = std::vector<uint32_t>( k_uUniformOffsets.begin(), k_uUniformOffsets.begin() + iface.uUniformMembers ),
                };
            }
            for ( uint32_t i = 0; i < iface.uSamplers; i++ )
                expected[ k_uLosslessSamplerBinding + i ] = SpirvDescriptor_t{ .sName = i ? "Sampler1" : "Sampler", .eKind = SpirvDescriptorKind::Sampler };
            for ( uint32_t i = 0; i < iface.uInputs; i++ )
                expected[ k_uLosslessInputBinding + i ] = SpirvDescriptor_t{ .sName = std::format( "Input{}", i + 1 ), .eKind = SpirvDescriptorKind::SampledImage };
            for ( uint32_t i = 0; i < iface.uOutputs; i++ )
            {
                expected[ k_uLosslessOutputBinding + i ] = SpirvDescriptor_t{
                    .sName = OutputName( eShader, i ),
                    .eKind = SpirvDescriptorKind::StorageImage,
                    .eFormat = iface.eOutputFormat,
                };
            }
            return expected;
        }

        std::string Describe( const SpirvDescriptor_t &descriptor )
        {
            std::string s = std::format( "'{}' set {} {}", descriptor.sName, descriptor.uSet, SpirvDescriptorKindName( descriptor.eKind ) );
            if ( descriptor.eKind == SpirvDescriptorKind::StorageImage )
                s += std::format( " format {}", uint32_t( descriptor.eFormat ) );
            for ( uint32_t uOffset : descriptor.uMemberOffsets )
                s += std::format( " +{}", uOffset );
            return s;
        }

        bool SameDescriptor( const SpirvDescriptor_t &a, const SpirvDescriptor_t &b )
        {
            return a.sName == b.sName && a.uSet == b.uSet && a.eKind == b.eKind && a.eFormat == b.eFormat && a.uMemberOffsets == b.uMemberOffsets;
        }

        // The first difference from the spec, or nothing.
        std::optional<std::string> CheckInterface( LosslessShader eShader, const LosslessShaderInterface_t &iface, const SpirvInterface_t &actual )
        {
            const std::array<uint32_t, 3> uExpectedSize = { iface.uLocalSize, iface.uLocalSize, 1 };
            if ( actual.uLocalSize != uExpectedSize )
                return std::format( "local size {}x{}x{}, expected {}x{}x1", actual.uLocalSize[ 0 ], actual.uLocalSize[ 1 ], actual.uLocalSize[ 2 ], iface.uLocalSize, iface.uLocalSize );
            if ( actual.bFloat16 != iface.bFloat16 )
                return std::format( "Float16 capability {}, expected {}", actual.bFloat16, iface.bFloat16 );

            const std::map<uint32_t, SpirvDescriptor_t> expected = ExpectedDescriptors( eShader, iface );
            for ( const auto &[ uBinding, descriptor ] : expected )
            {
                auto it = actual.descriptors.find( uBinding );
                if ( it == actual.descriptors.end() )
                    return std::format( "binding {} missing, expected {}", uBinding, Describe( descriptor ) );
                if ( !SameDescriptor( it->second, descriptor ) )
                    return std::format( "binding {} is {}, expected {}", uBinding, Describe( it->second ), Describe( descriptor ) );
            }
            for ( const auto &[ uBinding, descriptor ] : actual.descriptors )
            {
                if ( !expected.contains( uBinding ) )
                    return std::format( "unexpected binding {}: {}", uBinding, Describe( descriptor ) );
            }
            return std::nullopt;
        }

        // A translated module has no names or output formats, and its constants are whole registers.
        std::optional<std::string> CheckTranslated( LosslessShader eShader, const LosslessShaderInterface_t &iface, const SpirvInterface_t &actual )
        {
            if ( actual.uLocalSize != std::array<uint32_t, 3>{ iface.uLocalSize, iface.uLocalSize, 1 } )
                return std::format( "local size {}x{}x{}, expected {}x{}x1", actual.uLocalSize[ 0 ], actual.uLocalSize[ 1 ], actual.uLocalSize[ 2 ], iface.uLocalSize, iface.uLocalSize );
            const std::map<uint32_t, SpirvDescriptor_t> expected = ExpectedDescriptors( eShader, iface );
            for ( const auto &[ uBinding, descriptor ] : expected )
            {
                auto it = actual.descriptors.find( uBinding );
                if ( it == actual.descriptors.end() || it->second.eKind != descriptor.eKind )
                    return std::format( "binding {} is not the expected {}", uBinding, SpirvDescriptorKindName( descriptor.eKind ) );
            }
            if ( actual.descriptors.size() != expected.size() )
                return std::format( "{} bindings, expected {}", actual.descriptors.size(), expected.size() );
            return std::nullopt;
        }

        std::vector<uint32_t> WordsOf( const std::vector<uint8_t> &bytes )
        {
            std::vector<uint32_t> words( bytes.size() / sizeof( uint32_t ) );
            memcpy( words.data(), bytes.data(), words.size() * sizeof( uint32_t ) );
            return words;
        }
    }

    LosslessShaderInterface_t GetLosslessShaderInterface( LosslessShader eShader, LosslessSizeMode eMode, bool bFp16 )
    {
        const ShaderRow_t &row = k_Rows[ uint32_t( eShader ) ];
        const uint32_t uMode = uint32_t( eMode );
        return LosslessShaderInterface_t{
            .uLocalSize = row.uLocalSize,
            .uUniformMembers = row.uUniformMembers,
            .uSamplers = row.uSamplers,
            .uInputs = row.uInputs[ uMode ],
            .uOutputs = row.uOutputs[ uMode ],
            .eOutputFormat = row.eOutputFormat,
            .bFloat16 = bFp16 && !IsShared( eShader ),
        };
    }

    const char *LosslessShaderName( LosslessShader eShader )
    {
        return k_Rows[ uint32_t( eShader ) ].pszName;
    }

    uint32_t LosslessDirect3DResourceId( LosslessShader eShader, LosslessSizeMode eMode )
    {
        const uint32_t uIndex = uint32_t( eShader );
        const uint32_t uFirstFlow = uint32_t( LosslessShader::FlowEntry );
        return uIndex < uFirstFlow
            ? k_uCopyResource + uIndex
            : ( eMode == LosslessSizeMode::Balanced ? k_uBalancedFirstResource : k_uPerformanceFirstResource ) + uIndex - uFirstFlow;
    }

    uint32_t LosslessShaderResourceId( LosslessShader eShader, LosslessSizeMode eMode, bool bFp16 )
    {
        return LosslessDirect3DResourceId( eShader, eMode ) + ( bFp16 ? k_uFp16ResourceOffset : k_uFp32ResourceOffset );
    }

    std::optional<LosslessModules_t> ReadLosslessModules( const std::string &sDllPath, std::string &sError )
    {
        std::optional<CPeResources> oPe = CPeResources::Open( sDllPath, sError );
        if ( !oPe )
            return std::nullopt;

        LosslessModules_t modules;
        modules.sFileVersion = oPe->FileVersion().value_or( "without a version" );
        modules.ulDllSize = oPe->FileSize();
        auto Take = [&]( uint32_t uFirst, uint32_t uLast )
        {
            for ( uint32_t uId = uFirst; uId <= uLast; uId++ )
            {
                if ( const std::optional<std::span<const uint8_t>> oBytes = oPe->Find( k_uPeResourceTypeRcData, uId ) )
                    modules.resources[ uId ].assign( oBytes->begin(), oBytes->end() );
            }
        };
        Take( k_uLosslessFirstModule, k_uLosslessLastModule );
        if ( modules.resources.empty() )
            Take( k_uLosslessFirstDirect3DModule, k_uLosslessLastDirect3DModule );
        return modules;
    }

    std::optional<LosslessShaderSet_t> LoadLosslessShaders( const LosslessModules_t &modules, LosslessSizeMode eMode, bool bFp16, bool bTranslate, std::string &sError )
    {
        const bool bDirect3D = !modules.resources.empty() && modules.resources.rbegin()->first <= k_uLosslessLastDirect3DModule;
        LosslessShaderSet_t set;
        set.sFileVersion = modules.sFileVersion;
        for ( uint32_t i = 0; i < k_uLosslessShaderCount; i++ )
        {
            const LosslessShader eShader = LosslessShader( i );
            const uint32_t uId = bDirect3D ? LosslessDirect3DResourceId( eShader, eMode ) : LosslessShaderResourceId( eShader, eMode, bFp16 );
            auto Refuse = [&]( const std::string &sReason )
            {
                sError = std::format( "Lossless.dll {} ({} bytes): resource {} ({}): {}", set.sFileVersion, modules.ulDllSize, uId, LosslessShaderName( eShader ), sReason );
                return std::nullopt;
            };

            const auto it = modules.resources.find( uId );
            if ( it == modules.resources.end() )
                return Refuse( "missing" );
            const std::vector<uint8_t> &bytes = it->second;
            if ( bytes.size() % sizeof( uint32_t ) )
                return Refuse( std::format( "{} bytes is not whole SPIR-V words", bytes.size() ) );
            if ( bDirect3D && !bTranslate )
                return Refuse( "a Direct3D shader, which this device cannot run: it needs Vulkan 1.3" );

            std::string sReflectError;
            std::optional<std::vector<uint32_t>> oWords = bDirect3D ? TranslateDxbc( bytes, bFp16, sReflectError ) : WordsOf( bytes );
            if ( !oWords )
                return Refuse( sReflectError );
            std::vector<uint32_t> words = std::move( *oWords );
            const std::optional<SpirvInterface_t> oInterface = ReflectSpirv( words, sReflectError );
            if ( !oInterface )
                return Refuse( sReflectError );
            const LosslessShaderInterface_t iface = GetLosslessShaderInterface( eShader, eMode, bFp16 );
            if ( std::optional<std::string> oMismatch = bDirect3D ? CheckTranslated( eShader, iface, *oInterface ) : CheckInterface( eShader, iface, *oInterface ) )
                return Refuse( *oMismatch );

            set.modules[ i ] = std::move( words );
        }
        return set;
    }
}
