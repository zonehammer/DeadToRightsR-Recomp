// The edited look (dtr_custom.cpp).
#pragma once

#include <cstdint>
#include <filesystem>
#include <vector>

namespace dtr::custom
{
    void Load(const std::filesystem::path& hddDir);
    bool Any();   // whether the player has made a look
    // As xe::gpu::dtr_texture_replace: false if this texture isn't one that was edited.
    bool Replace(uint32_t format, uint32_t w, uint32_t h, bool tiled, uint32_t pitch, const uint8_t* data,
                 uint32_t& scale, std::vector<uint8_t>* rgba);
}
