#pragma once

#include "dto/AsciiResponseDto.hpp"

class AsciiService {
public:
  oatpp::Object<AsciiResponseDto> convertToAscii(
      const oatpp::String& palette,
      const oatpp::String& mediaType,
      const oatpp::String& mediaData) const;
};
