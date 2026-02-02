#pragma once
#include "grammar.hpp"
#include <vector>
#include <string>
#include <iostream>
#include <cctype> // for std::isspace
namespace crow_api {
    struct ParseTreeNode {
        std::string value;
        std::vector<std::string> actions; // "childIndex/childPos"
        bool die = false;
        int childSize = 0;
    };
    class BacktrackingParser {
        Grammar grammar;
        std::string input;
        int cursor;
        std::vector<ParseTreeNode> nodes;
    public:
        BacktrackingParser(const Grammar& g) : grammar(g), cursor(0) {}
        const std::vector<ParseTreeNode>& getNodes() const {
            return nodes;
        }
        bool parse(const std::string& inputStr) {
            input = inputStr;
            cursor = 0;
            nodes.clear();
            bool success = solve(grammar.startSymbol);
            if (!success || cursor != static_cast<int>(input.length())) {
                if (!nodes.empty()) {
                    nodes[0].die = true;
                }
                success = false;
            } else {
                // Optional: set childSize if not already done
                if (nodes.empty()) return false; // shouldn't happen
                if (nodes[0].childSize == 0) {
                    nodes[0].childSize = 1; // usually has one real child
                }
            }
            return success;
        }
    private:
        bool solve(const std::string& symbol) {
            int myIndex = nodes.size();
            nodes.push_back({symbol, {}, false, 0});
            // Handle epsilon (you already have this logic)
            if (symbol == "epsilon" || symbol == "ϵ") {
                nodes[myIndex].childSize = 0;
                return true;
            }
            // Terminal
            if (grammar.terminals.count(symbol)) {
                // Skip whitespace
                while (cursor < static_cast<int>(input.length()) && std::isspace(static_cast<unsigned char>(input[cursor]))) {
                    ++cursor;
                }
                int len = symbol.length();
                if (cursor + len <= static_cast<int>(input.length()) &&
                    input.substr(cursor, len) == symbol) {
                    cursor += len;
                    return true;
                }
                nodes[myIndex].die = true;
                return false;
                // Note: we do NOT pop terminals here — parent will pop if production fails
            }
            // Non-terminal: collect all productions for this symbol
            std::vector<Production> prods;
            for (const auto& p : grammar.productions) {
                if (p.lhs == symbol) {
                    prods.push_back(p);
                }
            }
            int entryCursor = cursor;
            size_t entryNodes = nodes.size(); // == myIndex + 1 (after pushing self)
            for (const auto& prod : prods) {
                cursor = entryCursor;
                // Temporary list of child indices created in this attempt
                std::vector<int> childrenThisAttempt;
                bool prodOk = true;
                int childPos = 1;
                // Important: remember how many actions we had before this production attempt
                size_t actionsBefore = nodes[myIndex].actions.size();
                for (const auto& childSym : prod.rhs) {
                    // Predict the index the next child will get
                    int expectedChildIndex = nodes.size();
                    std::string action = std::to_string(expectedChildIndex) + "/" + std::to_string(childPos);
                    nodes[myIndex].actions.push_back(action);
                    if (!solve(childSym)) {
                        prodOk = false;
                        break;
                    }
                    childrenThisAttempt.push_back(expectedChildIndex);
                    ++childPos;
                }
                if (prodOk) {
                    // This production succeeded → keep everything
                    nodes[myIndex].childSize = static_cast<int>(prod.rhs.size());
                    return true;
                }
                // Failure: backtracking demo — KEEP the nodes but mark them as died
                for (int idx : childrenThisAttempt) {
                    nodes[idx].die = true;
                }
                // Do NOT pop_back and do NOT resize actions — keep the history
            }
            // All productions failed
            nodes[myIndex].die = true;
            cursor = entryCursor;
            return false;
        }
    };
} // namespace crow_api