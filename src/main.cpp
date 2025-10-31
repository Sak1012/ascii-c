#include "config/AppComponent.hpp"
#include "controller/AsciiController.hpp"
#include "controller/StaticPageController.hpp"

#include <oatpp/network/Server.hpp>
#include <iostream>

int main() {
  oatpp::base::Environment::init();

  {
    AppComponent components;

    auto router = components.httpRouter.getObject();
    auto controller = AsciiController::createShared();
    router->addController(controller);

    auto staticController = StaticPageController::createShared();
    router->addController(staticController);

    auto connectionProvider = components.serverConnectionProvider.getObject();
    auto connectionHandler = components.connectionHandler.getObject();

    oatpp::network::Server server(connectionProvider, connectionHandler);

    auto portLabel = connectionProvider->getProperty("port").toString();
    const char* portString = (portLabel && portLabel->data()) ? portLabel->c_str() : "unknown";

    std::cout << "[ascii_c_backend] Listening on port " << portString << std::endl;

    server.run();
  }

  oatpp::base::Environment::destroy();
  return 0;
}
