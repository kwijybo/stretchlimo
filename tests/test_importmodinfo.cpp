#include "../src/core/importmodinfo.h"
#include <catch2/catch_test_macros.hpp>


TEST_CASE("Import mod info is serialized and restored", "[import]")
{
  ImportModInfo info;
  info.app_id = 3;
  info.action_type = ImportModInfo::download;
  info.local_source = "/tmp/local/archive.7z";
  info.remote_type = ImportModInfo::nexus;
  info.remote_source = "https://www.nexusmods.com/game/mods/42";
  info.remote_request_url = "nxm://game/mods/42/files/7?key=abc&expires=123&user_id=5";
  info.remote_mod_id = 42;
  info.remote_file_id = 7;
  info.remote_mod_name = "Example Mod";
  info.remote_file_name = "example.7z";
  info.remote_file_version = "1.2.3";
  info.remote_download_url = "https://cdn.example.com/example.7z?token=xyz";
  info.target_group_id = 11;
  info.parent_mod_id = 12;
  info.limo_mod_id = 13;
  info.target_path = "/tmp/staging/_download";
  info.current_path = "/tmp/staging/_download/example.7z";
  info.queue_time = std::chrono::time_point<std::chrono::high_resolution_clock>(
    std::chrono::nanoseconds(1700000000123456789LL));
  info.version_overwrite = "1.2.3-overwrite";
  info.name_overwrite = "Overwritten Name";
  info.last_action_was_successful = false;
  info.installer_flags = 5;
  info.root_level = 2;
  info.files.emplace_back("/tmp/source", "/tmp/destination");
  info.replace_mod = true;
  info.deployers = { 0, 2 };
  info.installer = "FOMOD";
  info.name = "Installed Name";
  info.version = "1.2.3";

  const Json::Value json = info.toJson();
  const ImportModInfo restored(json);

  REQUIRE(restored.app_id == info.app_id);
  REQUIRE(restored.action_type == info.action_type);
  REQUIRE(restored.local_source == info.local_source);
  REQUIRE(restored.remote_type == info.remote_type);
  REQUIRE(restored.remote_source == info.remote_source);
  REQUIRE(restored.remote_request_url == info.remote_request_url);
  REQUIRE(restored.remote_mod_id == info.remote_mod_id);
  REQUIRE(restored.remote_file_id == info.remote_file_id);
  REQUIRE(restored.remote_mod_name == info.remote_mod_name);
  REQUIRE(restored.remote_file_name == info.remote_file_name);
  REQUIRE(restored.remote_file_version == info.remote_file_version);
  REQUIRE(restored.remote_download_url == info.remote_download_url);
  REQUIRE(restored.target_group_id == info.target_group_id);
  REQUIRE(restored.parent_mod_id == info.parent_mod_id);
  REQUIRE(restored.limo_mod_id == info.limo_mod_id);
  REQUIRE(restored.target_path == info.target_path);
  REQUIRE(restored.current_path == info.current_path);
  REQUIRE(restored.queue_time == info.queue_time);
  REQUIRE(restored.version_overwrite == info.version_overwrite);
  REQUIRE(restored.name_overwrite == info.name_overwrite);
  REQUIRE(restored.last_action_was_successful == info.last_action_was_successful);
  REQUIRE(restored.installer_flags == info.installer_flags);
  REQUIRE(restored.root_level == info.root_level);
  REQUIRE(restored.files == info.files);
  REQUIRE(restored.replace_mod == info.replace_mod);
  REQUIRE(restored.deployers == info.deployers);
  REQUIRE(restored.installer == info.installer);
  REQUIRE(restored.name == info.name);
  REQUIRE(restored.version == info.version);
}

TEST_CASE("Incomplete import mod info JSON uses defaults", "[import]")
{
  Json::Value json(Json::objectValue);
  json["app_id"] = 1;
  json["action_type"] = static_cast<int>(ImportModInfo::extract);
  json["local_source"] = "/tmp/mod.zip";

  const ImportModInfo info(json);

  REQUIRE(info.app_id == 1);
  REQUIRE(info.action_type == ImportModInfo::extract);
  REQUIRE(info.local_source == "/tmp/mod.zip");
  REQUIRE(info.remote_type == ImportModInfo::local);
  REQUIRE(info.remote_mod_id == -1);
  REQUIRE(info.remote_file_id == -1);
  REQUIRE(info.target_group_id == -1);
  REQUIRE(info.parent_mod_id == -1);
  REQUIRE(info.limo_mod_id == -1);
  REQUIRE(info.last_action_was_successful);
  REQUIRE(info.files.empty());
  REQUIRE(info.deployers.empty());
}
