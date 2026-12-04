#include "ui/spirv_reflect.h"

#include <cstring>
#include <map>

namespace oot::ui::spirv {

    namespace {

        constexpr uint32_t MAGIC = 0x07230203;
        constexpr std::size_t HEADER_WORDS = 5;

        constexpr uint32_t OP_ENTRY_POINT = 15;
        constexpr uint32_t OP_DECORATE = 71;
        constexpr uint32_t DECORATION_BINDING = 33;
        constexpr uint32_t DECORATION_DESCRIPTOR_SET = 34;

        // A literal string: UTF-8, nul terminated, packed four bytes to a word from the low byte.
        std::string literal(const uint32_t* words, std::size_t count) {
            std::string text;
            for (std::size_t i = 0; i < count; ++i) {
                for (int b = 0; b < 4; ++b) {
                    const char c = static_cast<char>((words[i] >> (8 * b)) & 0xFF);
                    if (c == 0) {
                        return text;
                    }
                    text.push_back(c);
                }
            }
            return text;
        }

    } // namespace

    bool read(const uint8_t* data, std::size_t size, Module& out) {
        out = {};
        if (data == nullptr || size % 4 != 0 || size / 4 < HEADER_WORDS) {
            return false;
        }
        std::vector<uint32_t> words(size / 4);
        std::memcpy(words.data(), data, size);
        if (words[0] != MAGIC) {
            return false;
        }

        struct Decorated {
            Binding where;
            bool has_binding = false;
        };
        std::map<uint32_t, Decorated> decorated;

        for (std::size_t at = HEADER_WORDS; at < words.size();) {
            const uint32_t count = words[at] >> 16;
            const uint32_t opcode = words[at] & 0xFFFF;
            if (count == 0 || at + count > words.size()) {
                return false;
            }
            const uint32_t* operands = &words[at + 1];
            if (opcode == OP_ENTRY_POINT && count >= 4) {
                // Execution model, the function's id, then its name.
                out.entry_points.push_back(literal(operands + 2, count - 3));
            }
            else if (opcode == OP_DECORATE && count >= 4) {
                Decorated& d = decorated[operands[0]];
                if (operands[1] == DECORATION_BINDING) {
                    d.where.binding = operands[2];
                    d.has_binding = true;
                }
                else if (operands[1] == DECORATION_DESCRIPTOR_SET) {
                    d.where.set = operands[2];
                }
            }
            at += count;
        }

        for (const auto& [id, d] : decorated) {
            if (d.has_binding) {
                out.bindings.push_back(d.where);
            }
        }
        return true;
    }

} // namespace oot::ui::spirv
