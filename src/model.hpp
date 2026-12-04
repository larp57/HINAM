#pragma once
#include "http.hpp"

namespace hinam {
// Download weights through an existing local Ollama service.
void pull_model(LocalHttp& transport, unsigned short port, const std::string& model);
}
