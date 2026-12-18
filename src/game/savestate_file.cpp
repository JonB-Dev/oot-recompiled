#include "game/savestate_file.h"

#include "game/game.h"

#include <miniz/miniz.h>

#include <windows.h>

#include <array>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <mutex>
#include <vector>

namespace oot::savestate::file {

    namespace {

        constexpr char MAGIC[8] = { 'O', 'o', 'T', 'R', 'S', 'T', 'A', '1' };
        // Layout 2 (phase 222) adds the compatibility number and the patch layout; layout 1 was
        // stamped with the program file, and tools/savestate_upgrade.py turns one into the other.
        constexpr uint32_t LAYOUT_VERSION = 2;
        // The game's threads are a fixed handful (nine in this revision); anything past this is not
        // a file of ours.
        constexpr uint32_t MAX_THREADS = 32;
        // A patch layout is a few hundred names; anything past this is not a file of ours.
        constexpr uint32_t MAX_PATCH_LAYOUT = 1u << 20;

#pragma pack(push, 1)
        struct Header {
            char magic[8];
            uint32_t layout_version;
            uint32_t header_size;
            uint64_t program_size;  // the program that wrote it, for the log only
            uint32_t program_crc;
            uint32_t moment_crc;    // the slot's moment this state was taken with
            uint64_t rom_hash;
            uint32_t low_start;
            uint32_t low_size;
            uint32_t high_start;
            uint32_t high_size;
            uint32_t thread_count;
            uint32_t context_size;
            uint64_t time;
            uint32_t framebuffer;
            uint32_t compat;
            uint64_t body_stored;   // the deflated body's bytes in the file
            uint64_t body_size;     // the body's bytes once inflated
            uint32_t patch_layout_size;   // the patch layout's bytes, after the thread table
            uint32_t reserved;
        };
#pragma pack(pop)
        static_assert(sizeof(Header) == 0x68, "the header is 104 bytes");
        static_assert(sizeof(ThreadPlace) == 16, "a thread place is four words");

        constexpr uint64_t body_size_for(uint32_t thread_count) {
            return uint64_t(thread_count) * sizeof(recomp_context) + LOW_SIZE + HIGH_SIZE;
        }

        // The largest file that can be ours: the largest body deflated at its worst, and the rest.
        uint64_t max_file_size() {
            return sizeof(Header) + MAX_THREADS * sizeof(ThreadPlace) + MAX_PATCH_LAYOUT +
                   mz_compressBound(static_cast<mz_ulong>(body_size_for(MAX_THREADS))) + 4;
        }

        Identity read_identity() {
            Identity id;
            id.rom_hash = oot::game_entry().rom_hash;
            std::array<wchar_t, 4096> buffer{};
            const DWORD length = GetModuleFileNameW(nullptr, buffer.data(), static_cast<DWORD>(buffer.size()));
            if (length == 0 || length >= buffer.size()) {
                std::fprintf(stderr, "[savestate] the program file could not be named; no state will match\n");
                return id;
            }
            std::ifstream in(std::filesystem::path(buffer.data()), std::ios::binary);
            if (!in) {
                std::fprintf(stderr, "[savestate] the program file could not be read; no state will match\n");
                return id;
            }
            std::vector<char> chunk(1 << 20);
            mz_ulong crc = MZ_CRC32_INIT;
            while (in) {
                in.read(chunk.data(), static_cast<std::streamsize>(chunk.size()));
                const std::streamsize got = in.gcount();
                if (got <= 0) {
                    break;
                }
                crc = mz_crc32(crc, reinterpret_cast<const unsigned char*>(chunk.data()), static_cast<size_t>(got));
                id.program_size += static_cast<uint64_t>(got);
            }
            id.program_crc = static_cast<uint32_t>(crc);
            std::fprintf(stderr, "[savestate] this build is %llu bytes, CRC %08X\n",
                         static_cast<unsigned long long>(id.program_size), id.program_crc);
            return id;
        }

        bool refuse(std::string& why, const char* text) {
            why = text;
            return false;
        }

        template <typename T>
        void append(std::vector<uint8_t>& out, const T& value) {
            const uint8_t* p = reinterpret_cast<const uint8_t*>(&value);
            out.insert(out.end(), p, p + sizeof(T));
        }

        bool write_bytes(const std::filesystem::path& target, const std::vector<uint8_t>& bytes) {
            std::error_code ec;
            std::filesystem::create_directories(target.parent_path(), ec);
            const std::filesystem::path temp = target.string() + ".writing";
            {
                std::ofstream out(temp, std::ios::binary | std::ios::trunc);
                if (!out) {
                    return false;
                }
                out.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
                if (!out.good()) {
                    return false;
                }
            }
            std::filesystem::rename(temp, target, ec);
            if (ec) {
                std::filesystem::remove(target, ec);
                std::filesystem::rename(temp, target, ec);
            }
            return !ec;
        }

    } // namespace

    const Identity& current() {
        static std::once_flag once;
        static Identity identity;
        std::call_once(once, [] { identity = read_identity(); });
        return identity;
    }

    bool write(const std::filesystem::path& path, const State& state, std::string& why) {
        return write_as(path, state, current(), why);
    }

    bool read(const std::filesystem::path& path, State& state, std::string& why, bool body) {
        return read_as(path, state, current(), why, body);
    }

    bool write_as(const std::filesystem::path& path, const State& state, const Identity& identity, std::string& why) {
        const uint32_t threads = static_cast<uint32_t>(state.places.size());
        if (threads == 0 || threads > MAX_THREADS || state.contexts.size() != threads ||
            state.low.size() != LOW_SIZE || state.high.size() != HIGH_SIZE) {
            return refuse(why, "the state is not whole");
        }

        std::vector<uint8_t> body;
        body.reserve(static_cast<size_t>(body_size_for(threads)));
        for (const recomp_context& ctx : state.contexts) {
            append(body, ctx);
        }
        body.insert(body.end(), state.low.begin(), state.low.end());
        body.insert(body.end(), state.high.begin(), state.high.end());

        mz_ulong stored = mz_compressBound(static_cast<mz_ulong>(body.size()));
        std::vector<uint8_t> deflated(stored);
        if (mz_compress2(deflated.data(), &stored, body.data(), static_cast<mz_ulong>(body.size()), MZ_BEST_SPEED) != MZ_OK) {
            return refuse(why, "the state could not be compressed");
        }
        deflated.resize(stored);

        Header header{};
        std::memcpy(header.magic, MAGIC, sizeof(MAGIC));
        header.layout_version = LAYOUT_VERSION;
        header.header_size = sizeof(Header);
        header.program_size = identity.program_size;
        header.program_crc = identity.program_crc;
        header.moment_crc = state.moment_crc;
        header.rom_hash = identity.rom_hash;
        header.low_start = LOW_START;
        header.low_size = LOW_SIZE;
        header.high_start = HIGH_START;
        header.high_size = HIGH_SIZE;
        header.thread_count = threads;
        header.context_size = sizeof(recomp_context);
        header.time = state.time;
        header.framebuffer = state.framebuffer;
        header.compat = identity.compat;
        header.body_stored = stored;
        header.body_size = body.size();
        const std::vector<uint8_t> patch_layout = oot::patch_layout::serialize(state.layout);
        header.patch_layout_size = static_cast<uint32_t>(patch_layout.size());

        std::vector<uint8_t> bytes;
        bytes.reserve(sizeof(Header) + threads * sizeof(ThreadPlace) + patch_layout.size() + deflated.size() + 4);
        append(bytes, header);
        for (const ThreadPlace& place : state.places) {
            append(bytes, place);
        }
        bytes.insert(bytes.end(), patch_layout.begin(), patch_layout.end());
        bytes.insert(bytes.end(), deflated.begin(), deflated.end());
        const uint32_t crc = static_cast<uint32_t>(mz_crc32(MZ_CRC32_INIT, bytes.data(), bytes.size()));
        append(bytes, crc);

        if (!write_bytes(path, bytes)) {
            return refuse(why, "the state file could not be written");
        }
        return true;
    }

    bool read_as(const std::filesystem::path& path, State& state, const Identity& identity, std::string& why, bool body) {
        std::error_code ec;
        const uint64_t size = std::filesystem::file_size(path, ec);
        if (ec) {
            return refuse(why, "there is no state file");
        }
        if (size < sizeof(Header) + 4 || size > max_file_size()) {
            return refuse(why, "the state file is not a size a state can be");
        }
        std::ifstream in(path, std::ios::binary);
        std::vector<uint8_t> bytes(static_cast<size_t>(size));
        if (!in.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(size))) {
            return refuse(why, "the state file could not be read");
        }

        Header header{};
        std::memcpy(&header, bytes.data(), sizeof(Header));
        if (std::memcmp(header.magic, MAGIC, sizeof(MAGIC)) != 0) {
            return refuse(why, "not a state file");
        }
        if (header.layout_version < LAYOUT_VERSION) {
            return refuse(why, "a state file of an earlier layout (tools/savestate_upgrade.py carries it across)");
        }
        if (header.layout_version != LAYOUT_VERSION || header.header_size != sizeof(Header)) {
            return refuse(why, "a state file of another layout");
        }
        if (header.low_start != LOW_START || header.low_size != LOW_SIZE || header.high_start != HIGH_START ||
            header.high_size != HIGH_SIZE || header.context_size != sizeof(recomp_context)) {
            return refuse(why, "a state file of other memory ranges");
        }
        if (header.thread_count == 0 || header.thread_count > MAX_THREADS) {
            return refuse(why, "a state file with an impossible thread count");
        }
        if (header.body_size != body_size_for(header.thread_count)) {
            return refuse(why, "a state file whose body is the wrong size");
        }
        if (header.patch_layout_size == 0 || header.patch_layout_size > MAX_PATCH_LAYOUT) {
            return refuse(why, "a state file whose patch layout is not a size one can be");
        }
        const uint64_t places_end = sizeof(Header) + uint64_t(header.thread_count) * sizeof(ThreadPlace);
        const uint64_t body_start = places_end + header.patch_layout_size;
        if (body_start + header.body_stored + 4 != size) {
            return refuse(why, "a state file whose parts do not add up to its size");
        }
        uint32_t stored_crc = 0;
        std::memcpy(&stored_crc, bytes.data() + size - 4, 4);
        if (static_cast<uint32_t>(mz_crc32(MZ_CRC32_INIT, bytes.data(), static_cast<size_t>(size - 4))) != stored_crc) {
            return refuse(why, "the state file is damaged");
        }
        if (header.rom_hash != identity.rom_hash) {
            return refuse(why, "a state of another ROM");
        }
        if (header.compat != identity.compat) {
            return refuse(why, "a state of a version that keeps or restores a state differently");
        }

        state = State{};
        if (!oot::patch_layout::parse(bytes.data() + places_end, header.patch_layout_size, state.layout)) {
            return refuse(why, "a state file whose patch layout cannot be read");
        }
        state.places.resize(header.thread_count);
        std::memcpy(state.places.data(), bytes.data() + sizeof(Header), header.thread_count * sizeof(ThreadPlace));
        state.time = header.time;
        state.framebuffer = header.framebuffer;
        state.moment_crc = header.moment_crc;
        state.program_size = header.program_size;
        state.program_crc = header.program_crc;
        if (!body) {
            return true;
        }

        std::vector<uint8_t> inflated(static_cast<size_t>(header.body_size));
        mz_ulong inflated_size = static_cast<mz_ulong>(header.body_size);
        if (mz_uncompress(inflated.data(), &inflated_size, bytes.data() + body_start,
                          static_cast<mz_ulong>(header.body_stored)) != MZ_OK ||
            inflated_size != header.body_size) {
            return refuse(why, "the state file's body does not inflate to its size");
        }
        state.contexts.resize(header.thread_count);
        const uint8_t* p = inflated.data();
        for (recomp_context& ctx : state.contexts) {
            std::memcpy(&ctx, p, sizeof(recomp_context));
            p += sizeof(recomp_context);
        }
        state.low.assign(p, p + LOW_SIZE);
        p += LOW_SIZE;
        state.high.assign(p, p + HIGH_SIZE);
        return true;
    }

} // namespace oot::savestate::file
