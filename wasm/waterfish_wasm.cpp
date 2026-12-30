#include <cstdint>
#include <cstring>
#include <memory>
#include <string>
#include <vector>
#include "waterfish/nnue.h"
#include "waterfish/uci.h"

#if defined(__EMSCRIPTEN__)
#include <emscripten/emscripten.h>
#define WF_EXPORT EMSCRIPTEN_KEEPALIVE
#else
#define WF_EXPORT
#endif

namespace {

using LineCb = void (*)(const char*);
LineCb g_line_cb = nullptr;
std::unique_ptr<waterfish::UCI> g_uci;
std::unique_ptr<waterfish::nnue::Network> g_wasm_nnue;

void emit_line(const std::string& line) {
    if (g_line_cb) {
        g_line_cb(line.c_str());
    }
#if defined(__EMSCRIPTEN__)
    else {
        EM_ASM({
            if (typeof Module !== 'undefined' && typeof Module.onWaterfishLine === 'function') {
                Module.onWaterfishLine(UTF8ToString($0));
            }
        }, line.c_str());
    }
#endif
}

}  // namespace

extern "C" {

WF_EXPORT void wf_init() {
    g_uci = std::make_unique<waterfish::UCI>(emit_line);
    // Use smaller safe default Hash in browser WASM (16 MiB)
    g_uci->process_command("setoption name Hash value 16", true);
}

WF_EXPORT void wf_set_callback(LineCb cb) {
    g_line_cb = cb;
}

WF_EXPORT void wf_command(const char* cmd) {
    if (!g_uci) wf_init();
    if (!cmd) return;
    g_uci->process_command(std::string(cmd), true);
}

WF_EXPORT int wf_load_nnue_memory(const uint8_t* data, int size) {
    if (!g_uci) wf_init();
    if (!data || size <= 0) return 0;

    auto net = std::make_unique<waterfish::nnue::Network>();
    std::string err;
    if (!net->load_from_memory(data, static_cast<size_t>(size), &err)) {
        emit_line("info string error WASM NNUE load failed: " + err);
        return 0;
    }

    // Write temporarily to Emscripten MEMFS so standard UCI EvalFile works seamlessly
#if defined(__EMSCRIPTEN__)
    FILE* f = fopen("/wfnn.bin", "wb");
    if (f) {
        fwrite(data, 1, static_cast<size_t>(size), f);
        fclose(f);
        g_uci->process_command("setoption name EvalFile value /wfnn.bin", true);
        g_wasm_nnue = std::move(net);
        return 1;
    }
#endif
    return 0;
}

WF_EXPORT const char* wf_version() {
    return waterfish::ENGINE_VERSION;
}

}  // extern "C"
