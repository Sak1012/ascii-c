#pragma once

#include "service/AsciiService.hpp"

#include <algorithm>
#include <cctype>
#include <optional>
#include <sstream>
#include <string>
#include <vector>
#include <utility>

#include <oatpp/core/macro/component.hpp>
#include <oatpp/core/macro/codegen.hpp>
#include <oatpp/core/Types.hpp>
#include <oatpp/web/protocol/http/Http.hpp>
#include <oatpp/web/server/api/ApiController.hpp>

#include OATPP_CODEGEN_BEGIN(ApiController)

class AsciiController : public oatpp::web::server::api::ApiController {
public:
  explicit AsciiController(const std::shared_ptr<oatpp::data::mapping::ObjectMapper>& objectMapper,
                           std::shared_ptr<AsciiService> service)
      : oatpp::web::server::api::ApiController(objectMapper)
      , m_asciiService(std::move(service)) {}

  static std::shared_ptr<AsciiController> createShared() {
    OATPP_COMPONENT(std::shared_ptr<AsciiService>, asciiService);
    OATPP_COMPONENT(std::shared_ptr<oatpp::data::mapping::ObjectMapper>, objectMapper);
    return std::make_shared<AsciiController>(objectMapper, asciiService);
  }

  ENDPOINT("POST", "/api/ascii", convert,
           REQUEST(std::shared_ptr<IncomingRequest>, request)) {
    auto paletteValue = request->getQueryParameter("palette");

    const auto contentTypeHeader = request->getHeader(oatpp::web::protocol::http::Header::CONTENT_TYPE);
    if (!contentTypeHeader) {
      return createResponse(oatpp::web::protocol::http::Status::CODE_400,
                            "Missing Content-Type header for media payload.");
    }

    std::string contentTypeString;
    if (contentTypeHeader) {
      contentTypeString = static_cast<std::string>(contentTypeHeader);
    }
    const bool isMultipart = contentTypeString.rfind("multipart/form-data", 0) == 0;

    oatpp::String mediaBody = nullptr;
    oatpp::String effectiveContentType = contentTypeHeader;

    if (isMultipart) {
      const auto boundary = extractBoundary(contentTypeString);
      if (!boundary || boundary->empty()) {
        return createResponse(oatpp::web::protocol::http::Status::CODE_400,
                              "Multipart request is missing boundary definition.");
      }

      oatpp::String rawBody = request->readBodyToString();
      if (!rawBody || rawBody->empty()) {
        return createResponse(oatpp::web::protocol::http::Status::CODE_400,
                              "Media payload is empty.");
      }

      std::string errorMessage;
      const std::string buffer(rawBody->data(), static_cast<size_t>(rawBody->size()));
      const auto parts = parseMultipartBody(buffer, *boundary, errorMessage);
      if (!errorMessage.empty()) {
        return createResponse(oatpp::web::protocol::http::Status::CODE_400,
                              errorMessage.c_str());
      }

      oatpp::String palettePart = nullptr;
      oatpp::String mediaPart = nullptr;
      oatpp::String mediaContentType = nullptr;

      for (const auto& part : parts) {
        if (part.name == "palette") {
          palettePart = makeString(part.data);
        } else if (part.name == "media") {
          mediaPart = makeString(part.data);
          if (!part.contentType.empty()) {
            mediaContentType = oatpp::String(part.contentType.c_str());
          }
        }
      }

      if (palettePart) {
        paletteValue = palettePart;
      }

      if (!paletteValue || paletteValue->size() < 5) {
        return createResponse(oatpp::web::protocol::http::Status::CODE_400,
                              "Palette must be provided as a query parameter or multipart field and contain at least 5 characters.");
      }

      if (!mediaPart || mediaPart->empty()) {
        return createResponse(oatpp::web::protocol::http::Status::CODE_400,
                              "Multipart request must include a non-empty part named 'media'.");
      }

      mediaBody = mediaPart;
      if (mediaContentType && !mediaContentType->empty()) {
        effectiveContentType = mediaContentType;
      } else {
        effectiveContentType = "application/octet-stream";
      }
    } else {
      mediaBody = request->readBodyToString();
      if (!mediaBody || mediaBody->empty()) {
        return createResponse(oatpp::web::protocol::http::Status::CODE_400,
                              "Media payload is empty.");
      }

      if (!effectiveContentType || effectiveContentType->empty()) {
        effectiveContentType = "application/octet-stream";
      }
    }

    if (!paletteValue || paletteValue->size() < 5) {
      return createResponse(oatpp::web::protocol::http::Status::CODE_400,
                            "Palette must contain at least 5 characters.");
    }

    auto dto = m_asciiService->convertToAscii(paletteValue, effectiveContentType, mediaBody);
    return createDtoResponse(oatpp::web::protocol::http::Status::CODE_200, dto);
  }

private:
  std::shared_ptr<AsciiService> m_asciiService;

  struct MultipartPart {
    std::string name;
    std::string contentType;
    std::string data;
  };

  static std::string trim(std::string value) {
    const auto notSpace = [](unsigned char ch) { return !std::isspace(ch); };
    value.erase(value.begin(), std::find_if(value.begin(), value.end(), notSpace));
    value.erase(std::find_if(value.rbegin(), value.rend(), notSpace).base(), value.end());
    return value;
  }

  static std::optional<std::string> extractBoundary(const std::string& contentType) {
    const auto pos = contentType.find("boundary=");
    if (pos == std::string::npos) {
      return std::nullopt;
    }

    std::string boundary = contentType.substr(pos + 9);
    if (!boundary.empty() && boundary.front() == '"' && boundary.back() == '"' && boundary.size() > 1) {
      boundary = boundary.substr(1, boundary.size() - 2);
    }
    return boundary;
  }

  static std::vector<MultipartPart> parseMultipartBody(const std::string& body,
                                                       const std::string& boundary,
                                                       std::string& errorOut) {
    std::vector<MultipartPart> parts;
    const std::string delimiter = "--" + boundary;

    size_t searchPos = 0;
    while (true) {
      const size_t boundaryPos = body.find(delimiter, searchPos);
      if (boundaryPos == std::string::npos) {
        break;
      }

      size_t segmentStart = boundaryPos + delimiter.size();
      if (segmentStart + 2 <= body.size() && body.compare(segmentStart, 2, "--") == 0) {
        break; // reached final boundary
      }
      if (segmentStart + 2 <= body.size() && body.compare(segmentStart, 2, "\r\n") == 0) {
        segmentStart += 2;
      } else if (segmentStart < body.size() && body[segmentStart] == '\n') {
        segmentStart += 1;
      }

      const size_t headerEnd = body.find("\r\n\r\n", segmentStart);
      if (headerEnd == std::string::npos) {
        errorOut = "Malformed multipart segment: header terminator not found.";
        return {};
      }

      const std::string headers = body.substr(segmentStart, headerEnd - segmentStart);
      size_t dataStart = headerEnd + 4;

      const size_t nextBoundary = body.find(delimiter, dataStart);
      if (nextBoundary == std::string::npos) {
        errorOut = "Malformed multipart segment: closing boundary not found.";
        return {};
      }

      size_t dataEnd = nextBoundary;
      if (dataEnd >= 2 && body.compare(dataEnd - 2, 2, "\r\n") == 0) {
        dataEnd -= 2;
      }

      std::string data = body.substr(dataStart, dataEnd - dataStart);
      std::string name;
      std::string contentType;

      std::istringstream headerStream(headers);
      std::string headerLine;
      while (std::getline(headerStream, headerLine)) {
        if (!headerLine.empty() && headerLine.back() == '\r') {
          headerLine.pop_back();
        }

        std::string lowerLine = headerLine;
        std::transform(lowerLine.begin(), lowerLine.end(), lowerLine.begin(),
                       [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });

        if (lowerLine.rfind("content-disposition:", 0) == 0) {
          const auto namePos = lowerLine.find("name=");
          if (namePos != std::string::npos) {
            const auto firstQuote = headerLine.find('"', namePos);
            const auto secondQuote = (firstQuote != std::string::npos)
                                         ? headerLine.find('"', firstQuote + 1)
                                         : std::string::npos;
            if (firstQuote != std::string::npos &&
                secondQuote != std::string::npos &&
                secondQuote > firstQuote) {
              name = headerLine.substr(firstQuote + 1, secondQuote - firstQuote - 1);
            }
          }
        } else if (lowerLine.rfind("content-type:", 0) == 0) {
          const auto colonPos = headerLine.find(':');
          if (colonPos != std::string::npos) {
            contentType = trim(headerLine.substr(colonPos + 1));
          }
        }
      }

      if (!name.empty()) {
        parts.push_back(MultipartPart{std::move(name), std::move(contentType), std::move(data)});
      }

      searchPos = nextBoundary;
    }

    return parts;
  }

  static oatpp::String makeString(const std::string& value) {
    if (value.empty()) {
      return nullptr;
    }
    return oatpp::String(value);
  }
};

#include OATPP_CODEGEN_END(ApiController)
