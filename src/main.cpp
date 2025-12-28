#include <iostream>
#include "crow/app.h"

#define CROW_ENABLE_ASIO_STANDALONE


int main() {
    crow::SimpleApp app;

    CROW_ROUTE(app, "/")([](){
        return "Hello, Crow!";
    });

    app.port(18080).multithreaded().run();
}