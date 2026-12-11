#pragma once
#include <commons.pc.h>
#include <wasm-browser-content/WebContent.h>

namespace WebContent {

struct HttpResponse {
    int status;
    std::vector<char> bytes;
};

HttpResponse http_get(const char* url);

}
