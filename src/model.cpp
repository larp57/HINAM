#include "model.hpp"
#include <nlohmann/json.hpp>
#include <stdexcept>

namespace hinam {
void pull_model(LocalHttp& transport, unsigned short port, const std::string& model) {
    if (model.empty()) throw std::runtime_error("Select a model to download.");
    const auto body = nlohmann::json{{"model", model}, {"stream", false}}.dump();
    const auto response = transport.request(port, L"/api/pull", body, 14400000);
    if (transport.cancelled()) throw std::runtime_error("Request cancelled.");
    try {
        const auto result = nlohmann::json::parse(response);
        if (result.contains("error")) throw std::runtime_error(result.at("error").get<std::string>());
        if (result.value("status", "") != "success")
            throw std::runtime_error("Model download did not report success. Retry the download.");
    } catch (const nlohmann::json::exception&) {
        throw std::runtime_error("Ollama returned an invalid model download response.");
    }
}
}
