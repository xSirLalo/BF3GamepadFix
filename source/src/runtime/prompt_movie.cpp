#include "bf3/runtime/prompt_movie.hpp"
#include "bf3/hash.hpp"

namespace bf3::runtime {
patch::PromptLibrary make_ps3_prompt_movie(const std::uint8_t* bytes, std::size_t size) {
    if (!bytes || (size != 726805 && size != 662290))
        return {};
    const auto* expected = size == 726805
                               ? "b08315bdb9fb2599afd82d3c3d8ccdf2d3d84b350d0e8e2c105a4a895f96ce87"
                               : "f93da6d3734761f5c6b291a2b4ef8036449a7076c9028174e0f5a87562a61b4f";
    if (sha256(bytes, size) != expected)
        return {};
    auto result = patch::switch_prompt_widgets_to_ps3(Bytes(bytes, bytes + size));
    const auto* golden = size == 726805
                             ? "ac7f69ca69a2c3e36c5f36ae604f9551b6b334bd60b4c9b646ebfcd34b0b7d1e"
                             : "66c09206e8d45f761fa3bbd7406b8c30cfa77390ecfaba0e6f8a4d3a631de513";
    if (sha256(result.bytes) != golden)
        throw std::runtime_error("PS3 presentation output identity mismatch");
    return result;
}
} // namespace bf3::runtime
