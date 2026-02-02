#include <iostream>
#include "crow/app.h"
#include "crow/middlewares/cors.h"
#include "grammar.hpp"
#include "parser.hpp"
#include "operator_parser.hpp"

#define CROW_ENABLE_ASIO_STANDALONE


int main() {
    // 1. Define the App with CORS middleware
    crow::App<crow::CORSHandler> app;

    // 2. Configure CORS
    auto& cors = app.get_middleware<crow::CORSHandler>();
    cors
      .global()
        .headers("Content-Type", "Authorization")
        .methods("POST"_method, "GET"_method, "OPTIONS"_method)
        .origin("*"); // Allow all origins (dev only)

    // 3. Your routes...
    CROW_ROUTE(app, "/parse").methods("POST"_method)([](const crow::request& req){
        auto x = crow::json::load(req.body);
        if (!x)
            return crow::response(400, "Invalid JSON");

        std::string parsingType = x["parsingType"].s();
        std::string grammarStr = x["grammar"].s();
        std::string inputStr = x["input"].s();

        std::cout << "Received Parsing Request:" << std::endl;
        std::cout << "Type: " << parsingType << std::endl;
        std::cout << "Grammar: \n" << grammarStr << std::endl;
        std::cout << "Input: " << inputStr << std::endl;

        // 1. Process Grammar
        crow_api::Grammar g;
        g.parse(grammarStr);
        
        crow::json::wvalue result;
        // Initialize all expected keys globally to avoid frontend crashes
        result["firstVT"] = crow::json::wvalue::object();
        result["lastVT"] = crow::json::wvalue::object();
        result["precedenceTable"] = crow::json::wvalue::list();
        result["parsingSteps"] = crow::json::wvalue::list();
        result["parseTreeNodes"] = crow::json::wvalue::list();
        result["isValid"] = true;

        // 2. Process based on parsing type
        if (parsingType == "backtracking") {
            // Remove left recursion and left factoring ONLY if backtracking is chosen
            g.removeLeftRecursion();
            g.removeLeftFactoring();
            
            std::string newGrammar = g.toString();
            result["grammar"] = newGrammar;

            crow_api::BacktrackingParser parser(g);
            parser.parse(inputStr);
            
            const auto& nodes = parser.getNodes();
            crow::json::wvalue::list nodesJson;
            for(const auto& node : nodes) {
                crow::json::wvalue n;
                n["value"] = node.value;
                n["die"] = node.die;
                n["childSize"] = node.childSize;
                
                crow::json::wvalue::list actionsList;
                for(const auto& a : node.actions) {
                    actionsList.push_back(a);
                }
                n["actions"] = std::move(actionsList);
                
                nodesJson.push_back(std::move(n));
            }
            result["parseTreeNodes"] = std::move(nodesJson);
        } else if (parsingType == "operator" || parsingType == "precedence") {
            crow_api::OperatorPrecedenceParser opParser(g);
            auto val = opParser.validate();
            result["grammar"] = g.toString();
            result["isValid"] = val.isValid;
            
            if (val.isValid) {
                opParser.computeSets();
                
                // Populate FIRSTVT
                crow::json::wvalue fvtJson;
                for (const auto& pair : opParser.getFirstVT()) {
                    crow::json::wvalue::list list;
                    for (const auto& t : pair.second) list.push_back(t);
                    fvtJson[pair.first] = std::move(list);
                }
                result["firstVT"] = std::move(fvtJson);

                // Populate LASTVT
                crow::json::wvalue lvtJson;
                for (const auto& pair : opParser.getLastVT()) {
                    crow::json::wvalue::list list;
                    for (const auto& t : pair.second) list.push_back(t);
                    lvtJson[pair.first] = std::move(list);
                }
                result["lastVT"] = std::move(lvtJson);

                auto tableResult = opParser.buildTable();
                
                if (tableResult.success) {
                    // Table
                    crow::json::wvalue::list tableList;
                    const auto& terminals = opParser.getTerminalsList();
                    for (const auto& t1 : terminals) {
                        for (const auto& t2 : terminals) {
                            if (opParser.getTable().count({t1, t2})) {
                                crow::json::wvalue cell;
                                cell["row"] = t1;
                                cell["col"] = t2;
                                cell["rel"] = opParser.getTable().at({t1, t2});
                                tableList.push_back(std::move(cell));
                            }
                        }
                    }
                    result["precedenceTable"] = std::move(tableList);

                    // Steps
                    std::vector<std::string> tokens = g.tokenizeRHS(inputStr);
                    auto steps = opParser.parse(tokens);
                    crow::json::wvalue::list stepsJson;
                    for (const auto& s : steps) {
                        crow::json::wvalue step;
                        step["stack"] = s.stack;
                        step["input"] = s.input;
                        step["relation"] = s.relation;
                        step["action"] = s.action;
                        stepsJson.push_back(std::move(step));
                    }
                    result["parsingSteps"] = std::move(stepsJson);
                } else {
                    result["isValid"] = false;
                    result["error"] = tableResult.error;
                }
            } else {
                result["error"] = val.reason;
            }
        } else {
             // ... legacy or other
             result["grammar"] = g.toString();
        }

        std::string jsonStr = result.dump();
        std::cout << "Response JSON: " << jsonStr << std::endl;
        return crow::response(200, result);
    });

    app.port(18080).multithreaded().run();
}