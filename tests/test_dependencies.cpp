#include "../src/core/dependencycheck.h"
#include "../src/core/nexus/requirement.h"
#include <catch2/catch_test_macros.hpp>
#include <json/json.h>
#include <string>


TEST_CASE("Nexus requirements are parsed from JSON", "[nexus]")
{
  Json::Value json;
  json["modId"] = "2400";
  json["gameId"] = "1303";
  json["modName"] = "SMAPI - Stardew Modding API";
  json["url"] = "";
  json["externalRequirement"] = false;
  json["notes"] = "Install first";
  nexus::Requirement requirement(json);
  REQUIRE(requirement.mod_id == 2400);
  REQUIRE(requirement.game_id == 1303);
  REQUIRE(requirement.mod_name == "SMAPI - Stardew Modding API");
  REQUIRE(requirement.url.empty());
  REQUIRE_FALSE(requirement.external_requirement);
  REQUIRE(requirement.notes == "Install first");

  Json::Value numeric_json;
  numeric_json["modId"] = 123;
  numeric_json["gameId"] = 456;
  numeric_json["modName"] = "External requirement";
  numeric_json["url"] = "https://example.com";
  numeric_json["externalRequirement"] = true;
  nexus::Requirement numeric_requirement(numeric_json);
  REQUIRE(numeric_requirement.mod_id == 123);
  REQUIRE(numeric_requirement.game_id == 456);
  REQUIRE(numeric_requirement.url == "https://example.com");
  REQUIRE(numeric_requirement.external_requirement);
}

TEST_CASE("Missing mod dependencies are detected", "[dependencies]")
{
  nexus::ModRequirements mod_requirements;
  mod_requirements.game_id = 1303;
  mod_requirements.mod_name = "Content Patcher";
  nexus::Requirement requirement;
  requirement.mod_id = 2400;
  requirement.game_id = 1303;
  requirement.mod_name = "SMAPI - Stardew Modding API";
  mod_requirements.requirements.push_back(requirement);

  auto resolver = [](long) { return std::string{}; };

  SECTION("Installed requirement is satisfied")
  {
    const std::vector<InstalledRemoteMod> installed{ { "stardewvalley", 2400 } };
    const auto missing = findMissingDependencies(
      mod_requirements, "stardewvalley", installed, resolver);
    REQUIRE(missing.empty());
  }

  SECTION("Missing requirement contains download link")
  {
    const auto missing = findMissingDependencies(
      mod_requirements, "stardewvalley", {}, resolver);
    REQUIRE(missing.size() == 1);
    REQUIRE(missing[0].name == "SMAPI - Stardew Modding API");
    REQUIRE(missing[0].url ==
            "https://www.nexusmods.com/stardewvalley/mods/2400?tab=files");
    REQUIRE(missing[0].mod_id == 2400);
    REQUIRE_FALSE(missing[0].external);
  }

  SECTION("Cross game requirement is resolved")
  {
    nexus::Requirement cross_game;
    cross_game.mod_id = 55;
    cross_game.game_id = 9999;
    cross_game.mod_name = "Other game framework";
    mod_requirements.requirements.push_back(cross_game);

    auto domain_resolver = [](long game_id)
    { return game_id == 9999 ? std::string("skyrimspecialedition") : std::string{}; };
    const std::vector<InstalledRemoteMod> installed{ { "stardewvalley", 2400 },
                                                     { "skyrimspecialedition", 55 } };
    const auto missing = findMissingDependencies(
      mod_requirements, "stardewvalley", installed, domain_resolver);
    REQUIRE(missing.empty());

    const std::vector<InstalledRemoteMod> partial{ { "stardewvalley", 2400 } };
    const auto missing_cross = findMissingDependencies(
      mod_requirements, "stardewvalley", partial, domain_resolver);
    REQUIRE(missing_cross.size() == 1);
    REQUIRE(missing_cross[0].url ==
            "https://www.nexusmods.com/skyrimspecialedition/mods/55?tab=files");
  }

  SECTION("External requirement keeps its URL")
  {
    nexus::ModRequirements external_requirements;
    external_requirements.game_id = 1303;
    nexus::Requirement external_req;
    external_req.mod_name = "External tool";
    external_req.url = "https://example.com/tool";
    external_req.external_requirement = true;
    external_requirements.requirements.push_back(external_req);

    const auto missing = findMissingDependencies(
      external_requirements, "stardewvalley", {}, resolver);
    REQUIRE(missing.size() == 1);
    REQUIRE(missing[0].name == "External tool");
    REQUIRE(missing[0].url == "https://example.com/tool");
    REQUIRE(missing[0].external);
  }
}
