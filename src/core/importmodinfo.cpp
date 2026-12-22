#include "importmodinfo.h"

namespace
{
std::string readString(const Json::Value& json, const char* key, const std::string& fallback = "")
{
  if(json.isMember(key) && json[key].isString())
    return json[key].asString();
  return fallback;
}

int readInt(const Json::Value& json, const char* key, int fallback)
{
  if(json.isMember(key) && json[key].isInt())
    return json[key].asInt();
  return fallback;
}

long readLong(const Json::Value& json, const char* key, long fallback)
{
  if(json.isMember(key) && json[key].isIntegral())
    return json[key].asInt64();
  return fallback;
}

bool readBool(const Json::Value& json, const char* key, bool fallback)
{
  if(json.isMember(key) && json[key].isBool())
    return json[key].asBool();
  return fallback;
}
}

ImportModInfo::ImportModInfo(const Json::Value& json)
{
  app_id = readInt(json, "app_id", -1);
  const int action = readInt(json, "action_type", static_cast<int>(install));
  if(action >= download && action <= install)
    action_type = static_cast<ActionType>(action);
  local_source = readString(json, "local_source");
  const int remote = readInt(json, "remote_type", static_cast<int>(local));
  if(remote >= local && remote <= nexus)
    remote_type = static_cast<RemoteType>(remote);
  remote_source = readString(json, "remote_source");
  remote_request_url = readString(json, "remote_request_url");
  remote_mod_id = readLong(json, "remote_mod_id", -1);
  remote_file_id = readLong(json, "remote_file_id", -1);
  remote_mod_name = readString(json, "remote_mod_name");
  remote_file_name = readString(json, "remote_file_name");
  remote_file_version = readString(json, "remote_file_version");
  remote_download_url = readString(json, "remote_download_url");
  target_group_id = readInt(json, "target_group_id", -1);
  parent_mod_id = readInt(json, "parent_mod_id", -1);
  limo_mod_id = readInt(json, "limo_mod_id", -1);
  target_path = readString(json, "target_path");
  current_path = readString(json, "current_path");
  if(json.isMember("queue_time") && json["queue_time"].isIntegral())
  {
    queue_time = std::chrono::time_point<std::chrono::high_resolution_clock>(
      std::chrono::nanoseconds(json["queue_time"].asInt64()));
  }
  version_overwrite = readString(json, "version_overwrite");
  name_overwrite = readString(json, "name_overwrite");
  last_action_was_successful = readBool(json, "last_action_was_successful", true);
  installer_flags = readInt(json, "installer_flags", 0);
  root_level = readInt(json, "root_level", 0);
  if(json.isMember("files") && json["files"].isArray())
  {
    for(const auto& file : json["files"])
    {
      if(!file.isObject())
        continue;
      files.emplace_back(readString(file, "source"), readString(file, "destination"));
    }
  }
  replace_mod = readBool(json, "replace_mod", false);
  if(json.isMember("deployers") && json["deployers"].isArray())
  {
    for(const auto& deployer : json["deployers"])
    {
      if(deployer.isIntegral())
        deployers.push_back(deployer.asInt());
    }
  }
  installer = readString(json, "installer");
  name = readString(json, "name");
  version = readString(json, "version");
}

Json::Value ImportModInfo::toJson() const
{
  Json::Value json(Json::objectValue);
  json["app_id"] = app_id;
  json["action_type"] = static_cast<int>(action_type);
  json["local_source"] = local_source.string();
  json["remote_type"] = static_cast<int>(remote_type);
  json["remote_source"] = remote_source;
  json["remote_request_url"] = remote_request_url;
  json["remote_mod_id"] = static_cast<Json::Int64>(remote_mod_id);
  json["remote_file_id"] = static_cast<Json::Int64>(remote_file_id);
  json["remote_mod_name"] = remote_mod_name;
  json["remote_file_name"] = remote_file_name;
  json["remote_file_version"] = remote_file_version;
  json["remote_download_url"] = remote_download_url;
  json["target_group_id"] = target_group_id;
  json["parent_mod_id"] = parent_mod_id;
  json["limo_mod_id"] = limo_mod_id;
  json["target_path"] = target_path.string();
  json["current_path"] = current_path.string();
  json["queue_time"] = static_cast<Json::Int64>(
    std::chrono::duration_cast<std::chrono::nanoseconds>(queue_time.time_since_epoch()).count());
  json["version_overwrite"] = version_overwrite;
  json["name_overwrite"] = name_overwrite;
  json["last_action_was_successful"] = last_action_was_successful;
  json["installer_flags"] = installer_flags;
  json["root_level"] = root_level;
  json["files"] = Json::Value(Json::arrayValue);
  for(const auto& [source, destination] : files)
  {
    Json::Value file(Json::objectValue);
    file["source"] = source.string();
    file["destination"] = destination.string();
    json["files"].append(file);
  }
  json["replace_mod"] = replace_mod;
  json["deployers"] = Json::Value(Json::arrayValue);
  for(const int deployer : deployers)
    json["deployers"].append(deployer);
  json["installer"] = installer;
  json["name"] = name;
  json["version"] = version;
  return json;
}
