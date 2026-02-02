#pragma once

#include "grammar.hpp"
#include <vector>
#include <string>
#include <map>
#include <set>
#include <stack>
#include <algorithm>

namespace crow_api {

struct ParsingStep {
    std::string stack;
    std::string input;
    std::string relation;
    std::string action;
};

class OperatorPrecedenceParser {
    Grammar grammar;
    std::map<std::string, std::set<std::string>> firstVT;
    std::map<std::string, std::set<std::string>> lastVT;
    std::map<std::pair<std::string, std::string>, std::string> table;
    std::vector<std::string> terminalsList; // Including $
    std::map<std::string, int> precedenceLevels;
    std::map<std::string, std::string> associativity;

public:
    OperatorPrecedenceParser(const Grammar& g) : grammar(g) {
        // Default precedences
        precedenceLevels["*"] = 2;
        precedenceLevels["/"] = 2;
        precedenceLevels["+"] = 1;
        precedenceLevels["-"] = 1;
        precedenceLevels["id"] = 10;
        precedenceLevels["("] = 0;
        precedenceLevels[")"] = 0;

        associativity["*"] = "left";
        associativity["/"] = "left";
        associativity["+"] = "left";
        associativity["-"] = "left";
    }

    void setPrecedence(const std::string& op, int level) { precedenceLevels[op] = level; }
    void setAssociativity(const std::string& op, const std::string& assoc) { associativity[op] = assoc; }


    struct ValidationResult {
        bool isValid;
        std::string reason;
    };

    ValidationResult validate() {
        for (const auto& p : grammar.productions) {
            if (p.rhs.empty() || (p.rhs.size() == 1 && (p.rhs[0] == "epsilon" || p.rhs[0] == "ϵ"))) {
                return {false, "Grammar contains ϵ-productions (LHS: " + p.lhs + ")"};
            }
            for (size_t i = 0; i < p.rhs.size(); ++i) {
                if (grammar.nonTerminals.count(p.rhs[i])) {
                    if (i + 1 < p.rhs.size() && grammar.nonTerminals.count(p.rhs[i + 1])) {
                        return {false, "Grammar has adjacent non-terminals: " + p.rhs[i] + " and " + p.rhs[i + 1]};
                    }
                }
            }
        }
        return {true, ""};
    }

    void computeSets() {
        // Initialize
        for (const auto& nt : grammar.nonTerminals) {
            firstVT[nt] = {};
            lastVT[nt] = {};
        }

        bool changed = true;
        while (changed) {
            changed = false;
            for (const auto& p : grammar.productions) {
                const std::string& A = p.lhs;
                const auto& rhs = p.rhs;
                
                // FIRSTVT rules
                // 1. A -> a ... or A -> B a ...
                if (!rhs.empty()) {
                    if (grammar.terminals.count(rhs[0])) {
                        if (firstVT[A].insert(rhs[0]).second) changed = true;
                    } else if (rhs.size() >= 2 && grammar.terminals.count(rhs[1])) {
                        if (firstVT[A].insert(rhs[1]).second) changed = true;
                    }
                    // 2. A -> B ...
                    if (grammar.nonTerminals.count(rhs[0])) {
                        const std::string& B = rhs[0];
                        for (const auto& t : firstVT[B]) {
                            if (firstVT[A].insert(t).second) changed = true;
                        }
                    }
                }

                // LASTVT rules
                if (!rhs.empty()) {
                    int n = rhs.size();
                    // 1. A -> ... a or A -> ... a B
                    if (grammar.terminals.count(rhs[n - 1])) {
                        if (lastVT[A].insert(rhs[n - 1]).second) changed = true;
                    } else if (n >= 2 && grammar.terminals.count(rhs[n - 2])) {
                        if (lastVT[A].insert(rhs[n - 2]).second) changed = true;
                    }
                    // 2. A -> ... B
                    if (grammar.nonTerminals.count(rhs[n - 1])) {
                        const std::string& B = rhs[n - 1];
                        for (const auto& t : lastVT[B]) {
                            if (lastVT[A].insert(t).second) changed = true;
                        }
                    }
                }
            }
        }
    }

    struct TableResult {
        bool success;
        std::string error;
    };

    TableResult buildTable() {
        terminalsList.clear();
        for (const auto& t : grammar.terminals) terminalsList.push_back(t);
        terminalsList.push_back("$");

        for (const auto& p : grammar.productions) {
            const auto& rhs = p.rhs;
            for (size_t i = 0; i < rhs.size(); ++i) {
                // Rule: A -> ... a b ... => a = b
                if (i + 1 < rhs.size()) {
                    if (grammar.terminals.count(rhs[i]) && grammar.terminals.count(rhs[i+1])) {
                        if (!setRelation(rhs[i], rhs[i+1], "=")) return {false, "Conflict at (" + rhs[i] + "," + rhs[i+1] + ")"};
                    }
                    // Rule: A -> ... a B b ... => a = b
                    if (i + 2 < rhs.size()) {
                         if (grammar.terminals.count(rhs[i]) && grammar.nonTerminals.count(rhs[i+1]) && grammar.terminals.count(rhs[i+2])) {
                             if (!setRelation(rhs[i], rhs[i+2], "=")) return {false, "Conflict at (" + rhs[i] + "," + rhs[i+2] + ")"};
                         }
                    }
                    // Rule: A -> ... a B ... => a < FIRSTVT(B)
                    if (grammar.terminals.count(rhs[i]) && grammar.nonTerminals.count(rhs[i+1])) {
                        for (const auto& b : firstVT[rhs[i+1]]) {
                            if (!setRelation(rhs[i], b, "<")) return {false, "Conflict at (" + rhs[i] + "," + b + ")"};
                        }
                    }
                    // Rule: A -> ... B a ... => LASTVT(B) > a
                    if (grammar.nonTerminals.count(rhs[i]) && grammar.terminals.count(rhs[i+1])) {
                        for (const auto& b : lastVT[rhs[i]]) {
                            if (!setRelation(b, rhs[i+1], ">")) return {false, "Conflict at (" + b + "," + rhs[i+1] + ")"};
                        }
                    }
                }
            }
        }

        // $ relations
        for (const auto& b : firstVT[grammar.startSymbol]) {
            if (!setRelation("$", b, "<")) return {false, "Conflict at ($, " + b + ")"};
        }
        for (const auto& b : lastVT[grammar.startSymbol]) {
            if (!setRelation(b, "$", ">")) return {false, "Conflict at (" + b + ", $)"};
        }
        setRelation("$", "$", "accept");

        return {true, ""};
    }

    bool setRelation(const std::string& a, const std::string& b, const std::string& rel) {
        auto key = std::make_pair(a, b);
        if (table.count(key) && table[key] != rel) {
            // Conflict Resolution Logic
            // If both terminals have defined precedence levels
            if (precedenceLevels.count(a) && precedenceLevels.count(b)) {
                int prefA = precedenceLevels[a];
                int prefB = precedenceLevels[b];

                if (prefA > prefB) {
                    table[key] = ">";
                    return true;
                } else if (prefA < prefB) {
                    table[key] = "<";
                    return true;
                } else {
                    // Same precedence: use associativity
                    if (associativity.count(a) && associativity[a] == "left") {
                        table[key] = ">"; // Reduce
                        return true;
                    } else if (associativity.count(a) && associativity[a] == "right") {
                        table[key] = "<"; // Shift
                        return true;
                    }
                }
            }
            return false; // Still a conflict if rules don't apply
        }
        table[key] = rel;
        return true;
    }

    std::vector<ParsingStep> parse(std::vector<std::string> inputTokens) {
        inputTokens.push_back("$");
        std::stack<std::string> stack;
        stack.push("$");
        
        std::vector<ParsingStep> steps;
        int p = 0;

        while (true) {
            std::string stackStr = getStackContent(stack);
            std::string inputStr = getInputContent(inputTokens, p);
            
            // a: Topmost TERMINAL on stack
            std::string a = "";
            std::vector<std::string> stackList;
            {
                std::stack<std::string> temp = stack;
                while(!temp.empty()) { stackList.push_back(temp.top()); temp.pop(); }
                std::reverse(stackList.begin(), stackList.end());
                for(int i = stackList.size()-1; i>=0; --i) {
                    if (grammar.terminals.count(stackList[i]) || stackList[i] == "$") {
                        a = stackList[i];
                        break;
                    }
                }
            }

            // b: First TERMINAL of input
            std::string b = inputTokens[p];
            std::string rel = table.count({a, b}) ? table[{a, b}] : "";

            if (a == "$" && b == "$") {
                steps.push_back({stackStr, inputStr, "accept", "Accept ✅"});
                break;
            }

            if (rel == "<" || rel == "=") {
                // Shift
                steps.push_back({stackStr, inputStr, rel, "Shift " + b});
                stack.push(b);
                p++;
            } else if (rel == ">") {
                // Reduce
                // Standard Handle Identification: 
                // Scan left to find the leftmost terminal 'c' in the stack such that 
                // c < first_terminal_to_its_right. The handle starts immediately after 'c'.
                
                int leftTerminalIdx = -1;
                // We search from right to left for the boundary terminal
                for (int i = stackList.size() - 1; i >= 0; --i) {
                    if (grammar.terminals.count(stackList[i]) || stackList[i] == "$") {
                        // Check relation with the terminal to its right
                        int rightTerminalIdx = -1;
                        for (int k = i + 1; k < stackList.size(); ++k) {
                            if (grammar.terminals.count(stackList[k]) || stackList[k] == "$") {
                                rightTerminalIdx = k;
                                break;
                            }
                        }
                        
                        if (rightTerminalIdx != -1) {
                            if (table.count({stackList[i], stackList[rightTerminalIdx]}) && 
                                table[{stackList[i], stackList[rightTerminalIdx]}] == "<") {
                                leftTerminalIdx = i;
                                break;
                            }
                        }
                    }
                }

                if (leftTerminalIdx == -1) {
                    steps.push_back({stackStr, inputStr, "error", "Could not find handle boundary"});
                    break;
                }

                int handleStart = leftTerminalIdx + 1;
                std::vector<std::string> handle;
                for(int i = handleStart; i < stackList.size(); ++i) {
                    handle.push_back(stackList[i]);
                }

                // Look up production
                auto prod = grammar.findLHS(handle);
                std::string reductionAction = "Reduce";
                std::string lhs = "E";
                if (!prod.second.empty()) {
                    reductionAction += " " + prod.second;
                    lhs = prod.first;
                } else {
                    reductionAction += " (";
                    for(size_t i=0; i<handle.size(); ++i) reductionAction += handle[i] + (i<handle.size()-1?" ":"");
                    reductionAction += ")";
                }

                steps.push_back({stackStr, inputStr, rel, reductionAction});
                
                // Pop handle and push LHS
                for(size_t i=0; i<handle.size(); ++i) stack.pop();
                stack.push(lhs);
            } else {
                steps.push_back({stackStr, inputStr, "error", "No relation found"});
                break;
            }

            if (steps.size() > 500) {
                steps.push_back({"", "", "", "Loop limit reached"});
                break;
            }
        }
        return steps;
    }

    std::string getStackContent(std::stack<std::string> s) {
        std::vector<std::string> v;
        while(!s.empty()){ v.push_back(s.top()); s.pop(); }
        std::reverse(v.begin(), v.end());
        std::string res = "";
        for(size_t i=0; i<v.size(); ++i) res += v[i] + (i<v.size()-1?" ":"");
        return res;
    }

    std::string getInputContent(const std::vector<std::string>& v, int p) {
        std::string res = "";
        for(size_t i=p; i<v.size(); ++i) res += v[i] + (i<v.size()-1?" ":"");
        return res;
    }

    const std::map<std::string, std::set<std::string>>& getFirstVT() const { return firstVT; }
    const std::map<std::string, std::set<std::string>>& getLastVT() const { return lastVT; }
    const std::map<std::pair<std::string, std::string>, std::string>& getTable() const { return table; }
    const std::vector<std::string>& getTerminalsList() const { return terminalsList; }
};

} // namespace crow_api
