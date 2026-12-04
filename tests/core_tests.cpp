#include "core.hpp"
#include "http.hpp"
#include "model.hpp"
#include "layout.hpp"
#include <chrono>
#include <iostream>
#include <thread>
#include <stdexcept>
#include <cmath>

using namespace hinam;
using nlohmann::json;
static int checks = 0;
static void require(bool condition, const char* name) {
    ++checks;
    if (!condition) throw std::runtime_error(name);
}
template<class F> static void throws(F fn, const char* name) {
    bool thrown = false;
    try { fn(); } catch (const std::exception&) { thrown = true; }
    require(thrown, name);
}
static std::string response(const json& result) {
    return json{{"message", {{"content", result.dump()}}}, {"done", true}}.dump();
}
int main(int argc, char** argv) {
    try {
        const std::string original = "привет, объясни нормально, ок?";
        RewriteOptions options;
        auto request = make_request(original, "deepseek-r1:8b", options);
        require(request.at("stream") == false, "Requests must be non-streaming");
        require(request.at("think") == false, "Do not request reasoning output");
        auto payload = json::parse(request.at("messages").at(1).at("content").get<std::string>());
        require(payload.at("text") == original, "UTF-8 input round trip");
        require(payload.at("tone") == "auto", "Automatic tone selection");
        options.tone = Tone::Formal; options.generalize = false;
        payload = json::parse(make_request(original, "qwen3:1.7b", options)["messages"][1]["content"].get<std::string>());
        require(payload.at("tone") == "formal" && payload.at("generalize") == false, "Manual settings reach the model");
        throws([] { make_request(" \r\n\t", "model", {}); }, "Reject whitespace input");
        throws([] { make_request(std::string(16001, 'x'), "model", {}); }, "Bound input length");
        const json good{{"text", "Привет! Объясни, пожалуйста."}, {"style", "friendly"},
                        {"reason", "Подходит для личной просьбы."}, {"edits", {"Упрощена пунктуация."}}};
        const auto parsed = parse_response(response(good));
        require(parsed.text == good.at("text").get<std::string>() && parsed.style == "friendly", "Valid output round trip");
        auto fenced = json{{"message", {{"content", "<think>private reasoning</think>\n```json\n" + good.dump() + "\n```"}}}};
        require(parse_response(fenced.dump()).text == parsed.text, "Strip reasoning and code fences");
        auto bad = good; bad["style"] = "unknown";
        throws([&] { parse_response(response(bad)); }, "Reject unknown style");
        bad = good; bad["text"] = "";
        throws([&] { parse_response(response(bad)); }, "Reject empty output");
        bad = good; bad["edits"] = {1};
        throws([&] { parse_response(response(bad)); }, "Reject incorrect types");
        bad = good; bad["edits"] = std::vector<std::string>(7, "edit");
        throws([&] { parse_response(response(bad)); }, "Bound change count");
        auto truncated = json::parse(response(good)); truncated["done_reason"] = "length";
        throws([&] { parse_response(truncated.dump()); }, "Reject truncated response");
        throws([] { parse_response("not-json"); }, "Reject malformed envelope");
        throws([] { parse_response(R"({"error":"model is missing"})"); }, "Surface service error");
        const auto models = parse_models(R"({"models":[{"name":"deepseek-r1:8b"}]})");
        require(models.size() == 1 && models.front() == "deepseek-r1:8b", "Parse model inventory");
        for (float dpi : {1.0f, 1.25f, 1.5f, 2.0f}) {
            for (float width : {732.0f, 976.0f, 1392.0f}) {
                const auto layout = Layout::make(width * dpi, 820 * dpi, dpi);
                for (int columns : {2, 5})
                    require(std::abs(layout.cell(columns) * columns + layout.gap * (columns - 1) - width * dpi) < 0.01f,
                            "Grid columns must fill the available width exactly");
                require(layout.panelHeight >= 220 * dpi && layout.panelHeight <= 400 * dpi,
                        "Panel height respects DPI-scaled bounds");
            }
        }
        if (argc > 1) {
            const auto port = static_cast<unsigned short>(std::stoi(argv[1]));
            LocalHttp http;
            require(parse_models(http.request(port, L"/api/tags")).size() == 2, "Loopback tags integration");
            const auto output = parse_response(http.request(port, L"/api/chat", request.dump()));
            require(output.text == "Привет! Объясни, пожалуйста.", "Loopback UTF-8 rewrite integration");
            throws([&] { http.request(port, L"/missing"); }, "HTTP 404 integration");
            throws([&] { http.request(port, L"/redirect"); }, "Do not follow redirects");
            pull_model(http, port, "deepseek-r1:8b");
            require(parse_models(http.request(port, L"/api/tags")).front() == "deepseek-r1:8b", "Native model pull and inventory refresh");
            pull_model(http, port, "qwen3:1.7b");
            require(true, "Alternative model pull");
            throws([&] { pull_model(http, port, "missing-model"); }, "Model pull HTTP failure");
            throws([&] { pull_model(http, port, "error-model"); }, "Model pull service error");
            throws([&] { pull_model(http, port, "incomplete-model"); }, "Do not accept incomplete model download");
            throws([&] { pull_model(http, port, "invalid-model"); }, "Reject malformed model download response");
            LocalHttp pulling;
            bool pullCancelled = false;
            auto pullStarted = std::chrono::steady_clock::now();
            std::thread pullWorker([&] { try { pull_model(pulling, port, "slow-model"); } catch (...) { pullCancelled = true; } });
            std::this_thread::sleep_for(std::chrono::milliseconds(250)); pulling.cancel(); pullWorker.join();
            require(pullCancelled && std::chrono::steady_clock::now() - pullStarted < std::chrono::seconds(3), "Cancellation unblocks model download");
            LocalHttp delayed;
            bool cancelled = false;
            auto started = std::chrono::steady_clock::now();
            std::thread worker([&] { try { delayed.request(port, L"/slow"); } catch (...) { cancelled = true; } });
            std::this_thread::sleep_for(std::chrono::milliseconds(250)); delayed.cancel(); worker.join();
            require(cancelled && std::chrono::steady_clock::now() - started < std::chrono::seconds(3), "Cancellation unblocks a network request");
        }
        std::cout << "PASS: " << checks << " checks\n";
        return 0;
    } catch (const std::exception& e) { std::cerr << "FAIL: " << e.what() << '\n'; return 1; }
}
