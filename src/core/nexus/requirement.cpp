#include "requirement.h"
#include <exception>

using namespace nexus;

namespace
{
long parseId(const Json::Value& value)
{
  if(value.isNull())
    return -1;
  if(value.isString())
  {
    try
    {
      return std::stol(value.asString());
    }
    catch(const std::exception&)
    {
      return -1;
    }
  }
  if(value.isNumeric())
    return value.asInt64();
  return -1;
}
}

Requirement::Requirement(const Json::Value& json_body)
{
  mod_id = parseId(json_body["modId"]);
  game_id = parseId(json_body["gameId"]);
  mod_name = json_body["modName"].asString();
  url = json_body["url"].asString();
  external_requirement = json_body["externalRequirement"].asBool();
  notes = json_body["notes"].asString();
}
