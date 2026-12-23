// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Barış Hamil

// Direct3D 11 compute shaders as SPIR-V 1.6 modules with the Vulkan memory model, their b, s, t and
// u registers at the bindings the Lossless pipelines use.

#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace framegen
{
    // bFp16 keeps the shader's minimum-precision values at 16 bits. Nothing, with the reason, when
    // the bytes are not a shader that can be translated.
    std::optional<std::vector<uint32_t>> TranslateDxbc( std::span<const uint8_t> bytes, bool bFp16, std::string &sError );
}
