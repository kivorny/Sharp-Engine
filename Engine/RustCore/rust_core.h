#pragma once

#include <cstddef>
#include <cstdint>

extern "C" int generate_procedural_density_volume(
    float* output,
    std::size_t outputLength,
    std::uint32_t width,
    std::uint32_t height,
    std::uint32_t depth,
    float coverage,
    float scale);
