#pragma once

#include <iostream>
#include <vector>
#include <string>
#include <map>
#include <set>
#include <sstream>
#include <algorithm>

namespace crow_api {

// Structure to represent a production rule: LHS -> RHS
// RHS is a list of symbols (strings)
struct Production {
    std::string lhs;
    std::vector<std::string> rhs;
};

class Grammar {
public:
    std::vector<Production> productions;
    std::set<std::string> nonTerminals;
    std::set<std::string> terminals;
    std::string startSymbol;

    // Helper to split string by delimiter
    std::vector<std::string> split(const std::string& s, char delimiter) {
        std::vector<std::string> tokens;
        std::string token;
        std::istringstream tokenStream(s);
        while (std::getline(tokenStream, token, delimiter)) {
            // Trim whitespace
            token.erase(0, token.find_first_not_of(" \t\n\r"));
            token.erase(token.find_last_not_of(" \t\n\r") + 1);
            if (!token.empty()) {
                tokens.push_back(token);
            }
        }
        return tokens;
    }
    
    // Tokenizer for RHS (Space-based)
    std::vector<std::string> tokenizeRHS(const std::string& rhs) {
        std::vector<std::string> tokens;
        std::istringstream tokenStream(rhs);
        std::string token;
        while (tokenStream >> token) {
             // Handle epsilon check if needed, or assume user types it exactly
             // For strictness, we just take the token.
             // But we should support the unicode epsilon normalization
             if (token == "ϵ") {
                 tokens.push_back("epsilon");
             } else {
                 tokens.push_back(token);
             }
        }
        return tokens;
    }

    void parse(const std::string& grammarStr) {
        productions.clear();
        nonTerminals.clear();
        terminals.clear();
        
        std::vector<std::string> lines = split(grammarStr, '\n');
        for (const auto& line : lines) {
            if (line.empty()) continue;
            
            // Normalize arrow
            std::string normalizedLine = line;
            size_t uArrowPos = normalizedLine.find("→");
            while (uArrowPos != std::string::npos) {
                normalizedLine.replace(uArrowPos, 3, "->"); // → is 3 bytes in UTF-8
                uArrowPos = normalizedLine.find("→", uArrowPos);
            }

            // Expected format: LHS -> RHS | RHS ...
            size_t arrowPos = normalizedLine.find("->");
            if (arrowPos == std::string::npos) continue; // Invalid line

            std::string lhs = normalizedLine.substr(0, arrowPos);
            // Trim
            lhs.erase(0, lhs.find_first_not_of(" \t"));
            lhs.erase(lhs.find_last_not_of(" \t") + 1);
            
            nonTerminals.insert(lhs);
            if (startSymbol.empty()) startSymbol = lhs;

            std::string rhsCheck = normalizedLine.substr(arrowPos + 2);
            std::vector<std::string> rhsOptions = split(rhsCheck, '|');

            for (const auto& rhs : rhsOptions) {
                Production p;
                p.lhs = lhs;
                p.rhs = tokenizeRHS(rhs);
                productions.push_back(p);
            }
        }
        
        // Identify terminals (symbols not in nonTerminals and not epsilon)
        for (const auto& p : productions) {
            for (const auto& sym : p.rhs) {
                if (nonTerminals.find(sym) == nonTerminals.end() && sym != "epsilon" && sym != "ϵ") {
                    terminals.insert(sym);
                }
            }
        }
    }

    // Find LHS for a given handle in Operator Precedence context
    // Returns pair of {LHS, full production string}
    std::pair<std::string, std::string> findLHS(const std::vector<std::string>& handle) {
        for (const auto& p : productions) {
            if (p.rhs.size() != handle.size()) continue;

            bool match = true;
            for (size_t i = 0; i < p.rhs.size(); ++i) {
                bool pIsNT = nonTerminals.count(p.rhs[i]);
                bool hIsNT = (handle[i].length() == 1 && std::isupper(handle[i][0])); // Or check nonTerminals.count(handle[i]) if we want strictness

                if (pIsNT && hIsNT) continue; // Match NT to NT
                if (!pIsNT && !hIsNT && p.rhs[i] == handle[i]) continue; // Match T to T
                
                match = false;
                break;
            }

            if (match) {
                std::string full = "";
                for(size_t i=0; i<p.rhs.size(); ++i) full += p.rhs[i] + (i<p.rhs.size()-1?" ":"");
                full += " -> " + p.lhs;
                return {p.lhs, full};
            }
        }
        return {"", ""};
    }

    std::string toString() const {
        std::map<std::string, std::vector<std::string>> grouped;
        std::vector<std::string> order; 
        
        // Preserve order of appearance for LHS
        for(const auto& p : productions) {
            if(grouped.find(p.lhs) == grouped.end()) {
                order.push_back(p.lhs);
            }
            
            std::string rhsStr = "";
            if (p.rhs.empty() || (p.rhs.size() == 1 && p.rhs[0] == "epsilon")) {
                rhsStr = "ϵ";
            } else {
                for (size_t i = 0; i < p.rhs.size(); ++i) {
                    rhsStr += p.rhs[i] + (i < p.rhs.size() - 1 ? " " : "");
                }
            }
            grouped[p.lhs].push_back(rhsStr);
        }

        std::stringstream ss;
        for (const auto& lhs : order) {
            ss << lhs << " -> ";
            const auto& rhss = grouped[lhs];
            for (size_t i = 0; i < rhss.size(); ++i) {
                ss << rhss[i] << (i < rhss.size() - 1 ? " | " : "");
            }
            ss << "\n";
        }
        return ss.str();
    }

    void removeLeftRecursion() {
        // Capture original order of non-terminals
        std::map<std::string, int> orderMap;
        int rank = 0;
        for(const auto& p : productions) {
            if(orderMap.find(p.lhs) == orderMap.end()) {
                orderMap[p.lhs] = rank++;
            }
        }

        std::vector<std::string> keys;
        for(const auto& pair : orderMap) {
             keys.push_back(pair.first);
        }
        //Sort keys by rank to iterate in order
        std::sort(keys.begin(), keys.end(), [&](const std::string& a, const std::string& b){
            return orderMap[a] < orderMap[b];
        });
        
        // We use an index based approach to handle new non-terminals added during the process
        for(size_t i=0; i<keys.size(); ++i) {
            std::string A = keys[i];
            
            std::vector<Production> A_prods;
            std::vector<Production> other_prods;
            
            for(const auto& p : productions) {
                if(p.lhs == A) A_prods.push_back(p);
                else other_prods.push_back(p);
            }
            
            std::vector<std::vector<std::string>> alpha;
            std::vector<std::vector<std::string>> beta;
            
            for(const auto& p : A_prods) {
                if(!p.rhs.empty() && p.rhs[0] == A) {
                    // Recursive: A -> A alpha
                    std::vector<std::string> sub(p.rhs.begin() + 1, p.rhs.end());
                    if (sub.empty()) sub.push_back("epsilon"); 
                    alpha.push_back(sub);
                } else {
                    // Non-recursive: beta
                    beta.push_back(p.rhs);
                }
            }
            
            if(alpha.empty()) continue; // No left recursion for this non-terminal
            
            std::string A_prime = A + "'";
            while(nonTerminals.find(A_prime) != nonTerminals.end()) A_prime += "'";
            
            nonTerminals.insert(A_prime);
            // Assign A_prime a rank immediately after A
            orderMap[A_prime] = orderMap[A]; 
            
            // Remove old A productions and append new ones. 
            productions = other_prods;
            
            // Add A -> beta A'
            for(const auto& b : beta) {
                Production newP;
                newP.lhs = A;
                newP.rhs = b;
                if(newP.rhs.size() == 1 && (newP.rhs[0] == "epsilon" || newP.rhs[0] == "ϵ")) {
                    newP.rhs.clear();
                }
                newP.rhs.push_back(A_prime);
                productions.push_back(newP);
            }
            
             // Add A' -> alpha A' | epsilon
             for(const auto& a : alpha) {
                 Production newP;
                 newP.lhs = A_prime;
                 newP.rhs = a;
                 newP.rhs.push_back(A_prime);
                 productions.push_back(newP);
             }
             
             // A' -> epsilon
             Production epsP;
             epsP.lhs = A_prime;
             epsP.rhs = {"epsilon"};
             productions.push_back(epsP);
        }

        sortProductionsByMap(orderMap);
    }
    
    void removeLeftFactoring() {
        // Capture original order 
        std::map<std::string, int> orderMap;
        int rank = 0;
        for(const auto& p : productions) {
            if(orderMap.find(p.lhs) == orderMap.end()) {
                orderMap[p.lhs] = rank++;
            }
        }

        bool changed = true;
        while(changed) {
            changed = false;
            std::vector<std::string> keys;
            for(const auto& p : productions) {
                 if(std::find(keys.begin(), keys.end(), p.lhs) == keys.end()) keys.push_back(p.lhs);
            }
            
            for(const auto& A : keys) {
                std::map<std::string, std::vector<size_t>> paramGroups;
                for(size_t i=0; i<productions.size(); ++i) {
                    if(productions[i].lhs == A) {
                        if(!productions[i].rhs.empty()) {
                            paramGroups[productions[i].rhs[0]].push_back(i);
                        } else {
                             paramGroups["epsilon"].push_back(i);
                        }
                    }
                }
                
                for(auto& pair : paramGroups) {
                    if(pair.second.size() > 1 && pair.first != "epsilon") {
                         std::string alpha = pair.first;
                         std::string A_prime = A + "'";
                         while(nonTerminals.find(A_prime) != nonTerminals.end()) A_prime += "'";
                         
                         nonTerminals.insert(A_prime);
                         orderMap[A_prime] = orderMap[A]; // Keep together
                         
                         std::set<size_t> involved(pair.second.begin(), pair.second.end());
                         Production pAlpha;
                         pAlpha.lhs = A;
                         pAlpha.rhs = {alpha, A_prime};
                         
                         std::vector<Production> factoredProds;
                         for(size_t idx : pair.second) {
                             Production subP;
                             subP.lhs = A_prime;
                             if(productions[idx].rhs.size() > 1) {
                                 subP.rhs.assign(productions[idx].rhs.begin() + 1, productions[idx].rhs.end());
                             } else {
                                 subP.rhs = {"epsilon"};
                             }
                             factoredProds.push_back(subP);
                         }
                         
                         std::vector<Production> remaining;
                         for(size_t i=0; i<productions.size(); ++i) {
                             if(involved.find(i) == involved.end()) {
                                 remaining.push_back(productions[i]);
                             }
                         }
                         
                         productions = remaining;
                         productions.push_back(pAlpha);
                         productions.insert(productions.end(), factoredProds.begin(), factoredProds.end());
                         
                         changed = true;
                         break;
                    }
                }
                if(changed) break;
            }
        }
        sortProductionsByMap(orderMap);
    }

private:
    void sortProductionsByMap(const std::map<std::string, int>& orderMap) {
        std::stable_sort(productions.begin(), productions.end(), [&](const Production& a, const Production& b) {
            int rankA = (orderMap.count(a.lhs) ? orderMap.at(a.lhs) : 9999);
            int rankB = (orderMap.count(b.lhs) ? orderMap.at(b.lhs) : 9999);
            if (rankA != rankB) return rankA < rankB;
            if (a.lhs.length() != b.lhs.length()) return a.lhs.length() < b.lhs.length();
            return false; 
        });
    }
};

} // namespace crow_api
