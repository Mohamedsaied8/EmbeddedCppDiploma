#pragma once
/**
 * Minimal Claude Messages API client (raw HTTPS + cJSON - there is no
 * official C/C++ SDK). Keeps a short text-only conversation history.
 */
#include <deque>
#include <string>

class ClaudeClient {
public:
    /** Send the user's words, receive Claude's spoken-style reply. */
    bool ask(const std::string& user_text, std::string& reply);
    void reset() { history_.clear(); }

private:
    struct Turn { std::string user, assistant; };
    std::string build_request(const std::string& user_text) const;
    std::deque<Turn> history_;
};
