// SPDX-License-Identifier: GPL-3.0-or-later
// Update v65536 (main 7222E13E...) is a save-only build: the module accepts it, reads no game
// memory and never uses a guest mailbox, whatever the host offers. No game is needed.
#include "0100F43008C44000.cpp"
#include <cassert>
#include <cstdio>
#include <map>
#include <string>

namespace {
struct Fake {
    int memory_calls = 0, mailbox_calls = 0;
    std::map<std::string, long long> ints;
    std::map<std::string, std::string> texts;
};

EdenDsmodHostApi Host(Fake& f, std::size_t id_bytes) {
    EdenDsmodHostApi h{};
    h.abi_version = EDEN_DSMOD_MODULE_ABI_VERSION;
    h.struct_size = sizeof(EdenDsmodHostApi);
    h.abi_hash = EDEN_DSMOD_MODULE_ABI_HASH;
    h.userdata = &f;
    h.title_id = 0x0100F43008C44000ull;
    h.main_base = 0x100000;
    std::memcpy(h.build_id, za::kSaveOnlyBuildId, id_bytes);
    h.is_mapped = [](void* p, uint64_t, uint64_t) -> EdenDsmodBool {
        ++static_cast<Fake*>(p)->memory_calls;
        return EDEN_DSMOD_TRUE;
    };
    h.read_memory = [](void* p, uint64_t, void* out, size_t size) -> EdenDsmodBool {
        ++static_cast<Fake*>(p)->memory_calls;
        std::memset(out, 0, size);
        return EDEN_DSMOD_TRUE;
    };
    h.get_tick = [](void*) -> uint64_t { static uint64_t tick = 0; return tick += 10; };
    h.publish_i64 = [](void* p, const char* n, int64_t v) { static_cast<Fake*>(p)->ints[n] = v; };
    h.publish_f64 = [](void*, const char*, double) {};
    h.publish_text = [](void* p, const char* n, const char* v) { static_cast<Fake*>(p)->texts[n] = v; };
    h.get_i64 = [](void*, const char*, int64_t fallback) -> int64_t { return fallback; };
    h.get_f64 = [](void*, const char*, double fallback) -> double { return fallback; };
    h.log = [](void*, uint32_t, const char*) {};
    h.read_romfs = [](void*, const char*, uint64_t, void*, size_t) -> size_t { return 0; };
    return h;
}
}  // namespace

int main() {
    // The host's forms of the id: whole, trimmed, and Peanuts Native's 8-byte prefix.
    const std::string whole{za::kSaveOnlyBuildHex};
    for (const auto& hex : {whole, whole.substr(0, 40), whole.substr(0, 16) + std::string(48, '0'),
                            whole.substr(0, 16)})
        assert(SupportsBuild(hex.c_str()) == EDEN_DSMOD_TRUE);
    assert(SupportsBuild(std::string(za::kBuildHex).c_str()) == EDEN_DSMOD_TRUE);
    assert(SupportsBuild("0000000000000000000000000000000000000000000000000000000000000000") ==
           EDEN_DSMOD_FALSE);

    for (const std::size_t id_bytes : {std::size_t{32}, za::kSaveOnlyPrefixBytes}) {
        Fake f;
        const auto host = Host(f, id_bytes);
        void* m = Create(&host, nullptr);
        assert(m);
        // A host that offers a mailbox (a stale or foreign load plan): never used on this build.
        EdenDsmodHostExtensions guest{};
        guest.version = EDEN_DSMOD_EXT_VERSION;
        guest.struct_size = sizeof(guest);
        guest.abi_hash = EDEN_DSMOD_EXT_HASH;
        guest.userdata = &f;
        guest.mailbox_address = 0x290000;
        guest.mailbox_size = 4096;
        guest.load_u32 = [](void* p, uint32_t, uint32_t* out) -> EdenDsmodBool {
            ++static_cast<Fake*>(p)->mailbox_calls;
            *out = 1;
            return EDEN_DSMOD_TRUE;
        };
        guest.store_u32 = [](void* p, uint32_t, uint32_t) -> EdenDsmodBool {
            ++static_cast<Fake*>(p)->mailbox_calls;
            return EDEN_DSMOD_TRUE;
        };
        guest.store_u64 = [](void* p, uint32_t, uint64_t) -> EdenDsmodBool {
            ++static_cast<Fake*>(p)->mailbox_calls;
            return EDEN_DSMOD_TRUE;
        };
        ConfigureExtensions(m, &guest);
        for (int i = 0; i < 3; ++i) {
            Tick(m, &host);
            Sample(m, &host);
        }
        assert(OnAction(m, "moves_apply_guest", 0) == EDEN_DSMOD_FALSE);
        assert(OnAction(m, "native_box_exchange_guest", 0) == EDEN_DSMOD_FALSE);
        assert(f.memory_calls == 0);
        assert(f.mailbox_calls == 0);
        assert(f.ints["za.live.problem"] == 1);
        assert(f.ints["za.nativebox.available"] == 0);
        Destroy(m);
    }
    std::puts("za-saveonly: accepted, no memory reads, no mailbox");
}
