#pragma once

#include <oatpp/core/Types.hpp>
#include <oatpp/core/macro/codegen.hpp>

#include OATPP_CODEGEN_BEGIN(DTO)

class AsciiResponseDto : public oatpp::DTO {
  DTO_INIT(AsciiResponseDto, DTO)

  DTO_FIELD(String, asciiArt);
  DTO_FIELD(String, mediaType);
  DTO_FIELD(oatpp::List<String>, frames);
  DTO_FIELD(oatpp::List<Float64>, frameDurationsMs);
  DTO_FIELD(Int32, frameWidth);
  DTO_FIELD(Int32, frameHeight);
};

#include OATPP_CODEGEN_END(DTO)
