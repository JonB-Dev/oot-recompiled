#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

// What a SPIR-V module declares about itself: its entry points' names and the descriptor set and
// binding of each resource it decorates. Enough to check that a shader built for Vulkan matches
// the pipeline layout it will be bound with, which a Vulkan driver does not check for us.
namespace oot::ui::spirv {

    struct Binding {
        uint32_t set = 0;
        uint32_t binding = 0;
    };

    struct Module {
        std::vector<std::string> entry_points;
        std::vector<Binding> bindings;
    };

    // False when the bytes are not a well formed SPIR-V module.
    bool read(const uint8_t* data, std::size_t size, Module& out);

} // namespace oot::ui::spirv
