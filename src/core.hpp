#pragma once
#include <nlohmann/json.hpp>
#include <string>
#include <vector>

namespace hinam {
enum class Tone { Auto, Neutral, Friendly, Brief, Formal };
struct RewriteOptions {
    Tone tone = Tone::Auto;
    bool generalize = true;
    std::string destination = "Личная переписка";
};
struct RewriteResult {
    std::string text;
    std::string style;
    std::string reason;
    std::vector<std::string> edits;
};
std::string tone_id(Tone tone);
std::string tone_label(Tone tone);
bool has_text(const std::string& text);
nlohmann::json make_request(const std::string& input, const std::string& model,
                            const RewriteOptions& options);
RewriteResult parse_response(const std::string& body);
std::vector<std::string> parse_models(const std::string& body);
}
