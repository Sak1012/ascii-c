#pragma once

#include <cstdint>
#include <cstdlib>
#include <string>

#include <oatpp/core/macro/component.hpp>
#include "service/AsciiService.hpp"

#include <oatpp/network/Address.hpp>
#include <oatpp/network/tcp/server/ConnectionProvider.hpp>
#include <oatpp/web/server/HttpConnectionHandler.hpp>
#include <oatpp/web/server/HttpRouter.hpp>
#include <oatpp/parser/json/mapping/ObjectMapper.hpp>

class AppComponent {
public:

  OATPP_CREATE_COMPONENT(std::shared_ptr<oatpp::network::ServerConnectionProvider>, serverConnectionProvider)([] {
    std::uint16_t port = 8000;
    if (const char* envPort = std::getenv("ASCII_C_PORT")) {
      try {
        const int parsed = std::stoi(envPort);
        if (parsed > 0 && parsed < 65536) {
          port = static_cast<std::uint16_t>(parsed);
        }
      } catch (...) {
      }
    } else if (const char* fallback = std::getenv("PORT")) {
      try {
        const int parsed = std::stoi(fallback);
        if (parsed > 0 && parsed < 65536) {
          port = static_cast<std::uint16_t>(parsed);
        }
      } catch (...) {
      }
    }
    return oatpp::network::tcp::server::ConnectionProvider::createShared(
        {"0.0.0.0", port, oatpp::network::Address::IP_4});
  }());

  OATPP_CREATE_COMPONENT(std::shared_ptr<oatpp::web::server::HttpRouter>, httpRouter)([] {
    return oatpp::web::server::HttpRouter::createShared();
  }());

  OATPP_CREATE_COMPONENT(std::shared_ptr<oatpp::web::server::HttpConnectionHandler>, connectionHandler)([] {
    OATPP_COMPONENT(std::shared_ptr<oatpp::web::server::HttpRouter>, router);
    return oatpp::web::server::HttpConnectionHandler::createShared(router);
  }());

  OATPP_CREATE_COMPONENT(std::shared_ptr<oatpp::data::mapping::ObjectMapper>, jsonObjectMapper)([] {
    return oatpp::parser::json::mapping::ObjectMapper::createShared();
  }());

  OATPP_CREATE_COMPONENT(std::shared_ptr<AsciiService>, asciiService)([] {
    return std::make_shared<AsciiService>();
  }());
};
