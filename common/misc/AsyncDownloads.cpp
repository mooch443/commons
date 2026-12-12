#include <commons.pc.h>
#include "AsyncDownloads.h"
#include <misc/metastring.h>

namespace AsyncDownloads {
using namespace cmn;

std::string Download::toStr() const {
    return "Download<"+url+","+FileSize{downloaded}.toStr()+"/"+FileSize{size}.toStr()+">";
}
}

#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#include "emscripten/WebContent.h"

namespace AsyncDownloads {
namespace {
std::mutex mutex;
std::map<unsigned, Download> active;
unsigned next_id = 0;
}

extern "C" EMSCRIPTEN_KEEPALIVE unsigned commons_download_begin(const char* url) {
    std::scoped_lock lock(mutex);
    const auto id = ++next_id;
    active.emplace(id, Download{url, 0, 0});
    return id;
}

extern "C" EMSCRIPTEN_KEEPALIVE void commons_download_progress(unsigned id, double total, double received) {
    std::scoped_lock lock(mutex);
    auto& transfer = active.at(id);
    transfer.size = static_cast<uint64_t>(total);
    transfer.downloaded = static_cast<uint64_t>(received);
}

extern "C" EMSCRIPTEN_KEEPALIVE void commons_download_end(unsigned id) {
    std::scoped_lock lock(mutex);
    active.erase(id);
}

std::vector<Download> downloads() {
    std::scoped_lock lock(mutex);
    std::vector<Download> result;
    result.reserve(active.size());
    for(const auto& [id, transfer] : active)
        result.push_back(transfer);
    return result;
}

}

namespace WebContent {

extern "C" EMSCRIPTEN_KEEPALIVE char* commons_download_buffer(HttpResponse* response, size_t length) {
    try {
        response->bytes.resize(length);
        return response->bytes.data();
    } catch(const std::exception&) {
        return nullptr;
    }
}

// Explicit URLs and Python's HTTP binding both need the status and the response body.
EM_ASYNC_JS(int, get_url, (const char* path, unsigned id, void* output), {
    const xhr = new XMLHttpRequest();
    try {
        xhr.open('GET', UTF8ToString(path));
        xhr.responseType = 'arraybuffer';
        xhr.onprogress = e => Module['_commons_download_progress'](id, e.total, e.loaded);
        await new Promise(resolve => {
            xhr.onloadend = resolve;
            xhr.send();
        });
        const bytes = new Uint8Array(xhr.response);
        if (bytes.length) {
            const dest = Module['_commons_download_buffer'](output, bytes.length);
            if (!dest) return -1;
            HEAPU8.set(bytes, dest >>> 0);
        }
        return xhr.status;
    } catch { return 0; }
});

HttpResponse http_get(const char* url) {
    HttpResponse response{};
    const auto id = AsyncDownloads::commons_download_begin(url);
    response.status = get_url(url, id, &response);
    AsyncDownloads::commons_download_end(id);
    if(response.status < 0)
        throw std::bad_alloc();
    return response;
}

}

#endif
