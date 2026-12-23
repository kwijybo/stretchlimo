#include "../src/core/deployerfactory.h"
#include "../src/core/installer.h"
#include "../src/core/moddedapplication.h"
#include "test_utils.h"
#include <catch2/catch_test_macros.hpp>
#include <algorithm>
#include <catch2/matchers/catch_matchers_vector.hpp>
#include <iostream>
#include <ranges>


const int INSTALLER_FLAGS = Installer::preserve_case | Installer::preserve_directories;

TEST_CASE("Mods are installed", "[app]")
{
  resetStagingDir();
  ModdedApplication app(DATA_DIR / "staging", "test");
  ImportModInfo info;
  info.name = "mod 0";
  info.version = "1.0";
  info.installer = Installer::SIMPLEINSTALLER;
  info.current_path = DATA_DIR / "source" / "mod0.tar.gz";
  info.installer_flags = INSTALLER_FLAGS;
  app.installMod(info);
  verifyDirsAreEqual(DATA_DIR / "staging" / "0", DATA_DIR / "source" / "0");
  info.name = "mod 2";
  info.current_path = DATA_DIR / "source" / "mod2.tar.gz";
  app.installMod(info);
  verifyDirsAreEqual(DATA_DIR / "staging" / "1", DATA_DIR / "source" / "2");
  info.name = "mod 1";
  info.current_path = DATA_DIR / "source" / "mod1.zip";
  app.installMod(info);
  verifyDirsAreEqual(DATA_DIR / "staging" / "2", DATA_DIR / "source" / "1");

  info.name = "mod 0->2";
  info.current_path = DATA_DIR / "source" / "mod2.tar.gz";
  info.target_group_id = 0;
  info.replace_mod = true;
  app.installMod(info);
  verifyDirsAreEqual(DATA_DIR / "staging" / "0", DATA_DIR / "source" / "2");
  auto mod_info = app.getModInfo();
  REQUIRE(mod_info.size() == 3);
  REQUIRE(mod_info[0].mod.name == "mod 0->2");
}

TEST_CASE("Deployers are added", "[app]")
{
  resetStagingDir();
  resetAppDir();
  ModdedApplication app(DATA_DIR / "staging", "test");
  app.addDeployer({ DeployerFactory::SIMPLEDEPLOYER, "depl0", DATA_DIR / "app", Deployer::hard_link });
  ImportModInfo info;
  info.name = "mod 0";
  info.version = "1.0";
  info.installer = Installer::SIMPLEINSTALLER;
  info.current_path = DATA_DIR / "source" / "mod0.tar.gz";
  info.deployers = {0};
  info.installer_flags = INSTALLER_FLAGS;
  info.root_level = 0;
  app.installMod(info);
  info.name = "mod 1";
  info.current_path = DATA_DIR / "source" / "mod1.zip";
  app.installMod(info);
  info.name = "mod 2";
  info.current_path = DATA_DIR / "source" / "mod2.tar.gz";
  app.installMod(info);
  app.deployMods();
  verifyDirsAreEqual(DATA_DIR / "app", DATA_DIR / "target" / "mod012", true);
}

TEST_CASE("State is saved", "[app]")
{
  resetStagingDir();
  resetAppDir();
  ModdedApplication app(DATA_DIR / "staging", "test");
  app.addDeployer({ DeployerFactory::SIMPLEDEPLOYER, "depl0", DATA_DIR / "app", Deployer::hard_link });
  app.addDeployer({ DeployerFactory::SIMPLEDEPLOYER, "depl1", DATA_DIR / "app_2", Deployer::hard_link });
  app.addProfile(EditProfileInfo{ "test profile", "", -1 });
  app.addTool({"t1", "", "command string"});
  app.addTool({"t4", "", "/bin/prog.exe", true, 220, "/tmp", {{"VAR_1", "VAL_1"}}, "-arg", "-parg"});
  ImportModInfo info;
  info.name = "mod 0";
  info.version = "1.0";
  info.installer = Installer::SIMPLEINSTALLER;
  info.current_path = DATA_DIR / "source" / "mod0.tar.gz";
  info.deployers = {0};
  info.installer_flags = INSTALLER_FLAGS;
  info.root_level = 0;
  app.installMod(info);
  info.name = "mod 1";
  info.current_path = DATA_DIR / "source" / "mod1.zip";
  app.installMod(info);
  info.name = "mod 2";
  info.current_path = DATA_DIR / "source" / "mod2.tar.gz";
  info.deployers = { 0, 1 };
  app.installMod(info);

  ModdedApplication app2(DATA_DIR / "staging", "test2");
  REQUIRE_THAT(app.getDeployerNames(), Catch::Matchers::Equals(app2.getDeployerNames()));
  REQUIRE_THAT(app.getProfileNames(), Catch::Matchers::Equals(app2.getProfileNames()));
  REQUIRE_THAT(app.getLoadorder(0), Catch::Matchers::Equals(app2.getLoadorder(0)));
  auto app_tools = app.getAppInfo().tools;
  auto app2_tools = app2.getAppInfo().tools;
  REQUIRE(app_tools.size() == app2_tools.size());
  for(const auto& [tool_1, tool_2] : std::views::zip(app_tools, app2_tools))
  {
    REQUIRE(tool_1.getName() == tool_2.getName());
    REQUIRE(tool_1.getCommand(false) == tool_2.getCommand(false));
  }
  sfs::create_directories(DATA_DIR / "app_2");
  app2.deployMods();
  verifyDirsAreEqual(DATA_DIR / "app", DATA_DIR / "target" / "mod012", true);
  verifyDirsAreEqual(DATA_DIR / "app_2", DATA_DIR / "source" / "2", true);
  sfs::remove_all(DATA_DIR / "app_2");
}

TEST_CASE("Groups update loadorders", "[app]")
{
  resetStagingDir();
  ModdedApplication app(DATA_DIR / "staging", "test");
  app.addDeployer({ DeployerFactory::SIMPLEDEPLOYER, "depl0", DATA_DIR / "app", Deployer::hard_link });
  app.addDeployer({ DeployerFactory::SIMPLEDEPLOYER, "depl1", DATA_DIR / "app_2", Deployer::hard_link });
  ImportModInfo info;
  info.name = "mod 0";
  info.version = "1.0";
  info.installer = Installer::SIMPLEINSTALLER;
  info.current_path = DATA_DIR / "source" / "mod0.tar.gz";
  info.deployers = {0};
  info.installer_flags = INSTALLER_FLAGS;
  info.root_level = 0;
  app.installMod(info);
  info.name = "mod 1";
  info.deployers = { 0, 1 };
  info.current_path = DATA_DIR / "source" / "mod1.zip";
  app.installMod(info);
  app.createGroup(1, 0);
  REQUIRE_THAT(app.getLoadorder(0), Catch::Matchers::Equals(app.getLoadorder(1)));
  REQUIRE_THAT(app.getLoadorder(0),
               Catch::Matchers::Equals(std::vector<std::tuple<int, bool>>{ { 1, true } }));
  app.changeActiveGroupMember(0, 0);
  REQUIRE_THAT(app.getLoadorder(0),
               Catch::Matchers::Equals(std::vector<std::tuple<int, bool>>{ { 0, true } }));
  info.name = "mod 2";
  info.current_path = DATA_DIR / "source" / "mod2.tar.gz";
  app.installMod(info);
  REQUIRE_THAT(
    app.getLoadorder(0),
    Catch::Matchers::Equals(std::vector<std::tuple<int, bool>>{ { 0, true }, { 2, true } }));
  app.addModToGroup(2, 0);
  REQUIRE_THAT(app.getLoadorder(0),
               Catch::Matchers::Equals(std::vector<std::tuple<int, bool>>{ { 2, true } }));
}

TEST_CASE("Grouping mods in different deployers keeps deployer assignments", "[app]")
{
  resetStagingDir();
  ModdedApplication app(DATA_DIR / "staging", "test");
  app.addDeployer({ DeployerFactory::SIMPLEDEPLOYER, "depl0", DATA_DIR / "app", Deployer::hard_link });
  app.addDeployer({ DeployerFactory::SIMPLEDEPLOYER, "depl1", DATA_DIR / "app_2", Deployer::hard_link });
  ImportModInfo info;
  info.name = "mod 0";
  info.version = "1.0";
  info.installer = Installer::SIMPLEINSTALLER;
  info.current_path = DATA_DIR / "source" / "mod0.tar.gz";
  info.deployers = { 0 };
  info.installer_flags = INSTALLER_FLAGS;
  info.root_level = 0;
  app.installMod(info);
  info.name = "mod 1";
  info.current_path = DATA_DIR / "source" / "mod1.zip";
  info.deployers = { 1 };
  app.installMod(info);

  app.createGroup(0, 1);
  REQUIRE_THAT(app.getLoadorder(0),
               Catch::Matchers::Equals(std::vector<std::tuple<int, bool>>{ { 0, true } }));
  REQUIRE(app.getLoadorder(1).empty());

  app.changeActiveGroupMember(0, 1);
  REQUIRE(app.getLoadorder(0).empty());
  REQUIRE_THAT(app.getLoadorder(1),
               Catch::Matchers::Equals(std::vector<std::tuple<int, bool>>{ { 1, true } }));

  {
    ModdedApplication reloaded(DATA_DIR / "staging", "test2");
    REQUIRE(reloaded.getLoadorder(0).empty());
    REQUIRE_THAT(reloaded.getLoadorder(1),
                 Catch::Matchers::Equals(std::vector<std::tuple<int, bool>>{ { 1, true } }));
    reloaded.changeActiveGroupMember(0, 0);
    REQUIRE_THAT(reloaded.getLoadorder(0),
                 Catch::Matchers::Equals(std::vector<std::tuple<int, bool>>{ { 0, true } }));
    REQUIRE(reloaded.getLoadorder(1).empty());
    reloaded.removeModFromGroup(0);
    REQUIRE_THAT(reloaded.getLoadorder(0),
                 Catch::Matchers::Equals(std::vector<std::tuple<int, bool>>{ { 0, true } }));
    REQUIRE_THAT(reloaded.getLoadorder(1),
                 Catch::Matchers::Equals(std::vector<std::tuple<int, bool>>{ { 1, true } }));
  }
}

TEST_CASE("Mods are split", "[app]")
{
  resetStagingDir();
  ModdedApplication app(DATA_DIR / "staging", "test");
  app.addDeployer(
    { DeployerFactory::SIMPLEDEPLOYER, "depl0", DATA_DIR / "source" / "split" / "targets", Deployer::hard_link });
  app.addDeployer({ DeployerFactory::CASEMATCHINGDEPLOYER,
                    "depl1",
                    DATA_DIR / "source" / "split" / "targets" / "a",
                    Deployer::hard_link });
  app.addDeployer({ DeployerFactory::SIMPLEDEPLOYER,
                    "depl3",
                    DATA_DIR / "source" / "split" / "targets" / "a" / "b",
                    Deployer::hard_link });
  app.addDeployer({ DeployerFactory::SIMPLEDEPLOYER,
                    "depl3",
                    DATA_DIR / "source" / "split" / "targets" / "a" / "b" / "123",
                    Deployer::hard_link });
  app.addDeployer({ DeployerFactory::SIMPLEDEPLOYER,
                    "depl4",
                    DATA_DIR / "source" / "split" / "targets" / "a" / "c",
                    Deployer::hard_link });
  app.addDeployer({ DeployerFactory::SIMPLEDEPLOYER,
                    "depl2",
                    DATA_DIR / "source" / "split" / "targets" / "d",
                    Deployer::hard_link });
  ImportModInfo info;
  info.name = "mod 0";
  info.version = "1.0";
  info.installer = Installer::SIMPLEINSTALLER;
  info.current_path = DATA_DIR / "source" / "split" / "mod";
  info.deployers = {0};
  info.installer_flags = INSTALLER_FLAGS;
  info.root_level = 0;
  app.installMod(info);
  sfs::remove(DATA_DIR / "staging" / "lmm_mods.json");
  sfs::remove(DATA_DIR / "staging" / ".lmm_mods.json.bak");
  verifyDirsAreEqual(DATA_DIR / "staging", DATA_DIR / "target" / "split");
}

TEST_CASE("Split mods are grouped", "[app]")
{
  resetStagingDir();
  ModdedApplication app(DATA_DIR / "staging", "test");
  app.addDeployer(
    { DeployerFactory::SIMPLEDEPLOYER, "depl0", DATA_DIR / "source" / "split" / "targets", Deployer::hard_link });
  app.addDeployer({ DeployerFactory::CASEMATCHINGDEPLOYER,
                    "depl1",
                    DATA_DIR / "source" / "split" / "targets" / "a",
                    Deployer::hard_link });
  app.addDeployer({ DeployerFactory::SIMPLEDEPLOYER,
                    "depl3",
                    DATA_DIR / "source" / "split" / "targets" / "a" / "b",
                    Deployer::hard_link });
  app.addDeployer({ DeployerFactory::SIMPLEDEPLOYER,
                    "depl2",
                    DATA_DIR / "source" / "split" / "targets" / "d",
                    Deployer::hard_link });
  ImportModInfo info;
  info.name = "mod 0";
  info.version = "1.0";
  info.installer = Installer::SIMPLEINSTALLER;
  info.current_path = DATA_DIR / "source" / "split" / "mod";
  info.deployers = { 0 };
  info.installer_flags = INSTALLER_FLAGS;
  info.root_level = 0;
  app.installMod(info);

  const auto mod_info = app.getModInfo();
  REQUIRE(mod_info.size() > 1);
  const auto root_iter = std::find_if(mod_info.begin(),
                                      mod_info.end(),
                                      [](const ModInfo& mod) { return mod.parent_mod_id == -1; });
  REQUIRE(root_iter != mod_info.end());
  const int root_id = root_iter->mod.id;
  const auto grouped_mods = app.getGroupedMods(root_id);
  REQUIRE(grouped_mods.size() == mod_info.size());
  for(const auto& mod : mod_info)
  {
    REQUIRE(app.getModParent(mod.mod.id) != mod.mod.id);
    REQUIRE(std::ranges::find(grouped_mods, mod.mod.id) != grouped_mods.end());
  }

  const int child_id = mod_info[1].mod.id;
  app.setModStatus(0, child_id, false);
  for(const auto& mod : app.getModInfo())
  {
    for(const bool status : mod.deployer_statuses)
      REQUIRE_FALSE(status);
  }

  app.uninstallMods({ child_id });
  REQUIRE(app.getModInfo().empty());
}

TEST_CASE("Mods are uninstalled", "[app]")
{
  resetStagingDir();
  ModdedApplication app(DATA_DIR / "staging", "test");
  app.addDeployer({ DeployerFactory::SIMPLEDEPLOYER, "depl0", DATA_DIR / "app", Deployer::hard_link });
  app.addDeployer({ DeployerFactory::SIMPLEDEPLOYER, "depl1", DATA_DIR / "app_2", Deployer::hard_link });
  ImportModInfo info;
  info.name = "mod 0";
  info.version = "1.0";
  info.installer = Installer::SIMPLEINSTALLER;
  info.current_path = DATA_DIR / "source" / "mod0.tar.gz";
  info.deployers = {0};
  info.installer_flags = INSTALLER_FLAGS;
  info.root_level = 0;
  app.installMod(info);
  info.name = "mod 1";
  info.current_path = DATA_DIR / "source" / "mod1.zip";
  app.installMod(info);
  info.name = "mod 2";
  info.current_path = DATA_DIR / "source" / "mod2.tar.gz";
  info.deployers = { 0, 1 };
  info.target_group_id = 1;
  app.installMod(info);
  app.uninstallMods({ 0, 2 });
  auto mod_info = app.getModInfo();
  REQUIRE(mod_info.size() == 1);
  REQUIRE(mod_info[0].mod.id == 1);
  REQUIRE(mod_info[0].mod.name == "mod 1");
  REQUIRE_THAT(mod_info[0].deployer_ids, Catch::Matchers::Equals(std::vector<int>{ 0, 1 }));
  REQUIRE_THAT(app.getLoadorder(0),
               Catch::Matchers::Equals(std::vector<std::tuple<int, bool>>{ { 1, true } }));
  REQUIRE_THAT(app.getLoadorder(1),
               Catch::Matchers::Equals(std::vector<std::tuple<int, bool>>{ { 1, true } }));
  verifyDirsAreEqual(DATA_DIR / "staging", DATA_DIR / "target" / "remove" / "simple");

  info.deployers = { 0 };
  info.target_group_id = -1;
  info.name = "mod 0";
  info.current_path = DATA_DIR / "source" / "mod0.tar.gz";
  app.installMod(info);
  info.name = "mod 2";
  info.current_path = DATA_DIR / "source" / "mod2.tar.gz";
  info.target_group_id = 1;
  app.installMod(info);
  app.uninstallGroupMembers({ 1 });
  mod_info = app.getModInfo();
  REQUIRE(mod_info.size() == 2);
  REQUIRE(mod_info[0].mod.id == 1);
  REQUIRE(mod_info[0].mod.name == "mod 1");
  REQUIRE(mod_info[0].group == -1);
  REQUIRE(mod_info[1].mod.id == 2);
  REQUIRE(mod_info[1].mod.name == "mod 0");
  REQUIRE_THAT(
    app.getLoadorder(0),
    Catch::Matchers::Equals(std::vector<std::tuple<int, bool>>{ { 1, true }, { 2, true } }));
  REQUIRE_THAT(app.getLoadorder(1),
               Catch::Matchers::Equals(std::vector<std::tuple<int, bool>>{ { 1, true } }));
  verifyDirsAreEqual(DATA_DIR / "staging", DATA_DIR / "target" / "remove" / "version");
}

TEST_CASE("Debug sessions snapshot, apply and restore mod states", "[app]")
{
  resetStagingDir();
  resetAppDir();
  ModdedApplication app(DATA_DIR / "staging", "test");
  app.addDeployer({ DeployerFactory::SIMPLEDEPLOYER, "depl0", DATA_DIR / "app", Deployer::hard_link });
  ImportModInfo info;
  info.name = "mod 0";
  info.version = "1.0";
  info.installer = Installer::SIMPLEINSTALLER;
  info.current_path = DATA_DIR / "source" / "mod0.tar.gz";
  info.deployers = { 0 };
  info.installer_flags = INSTALLER_FLAGS;
  info.root_level = 0;
  app.installMod(info);
  info.name = "mod 1";
  info.current_path = DATA_DIR / "source" / "mod1.zip";
  app.installMod(info);
  info.name = "mod 2";
  info.current_path = DATA_DIR / "source" / "mod2.tar.gz";
  app.installMod(info);

  // Mod 1 is disabled before the session and must never be enabled by it.
  app.setModStatus(0, 1, false);
  app.startDebugSession();
  REQUIRE(app.hasDebugSession());
  REQUIRE(sfs::exists(DATA_DIR / "staging" / ModdedApplication::DEBUG_SESSION_FILE_NAME));
  const DebugSession* session = app.debugSession();
  REQUIRE(session != nullptr);
  REQUIRE(session->candidateRoots() == std::vector<int>{ 0, 2 });
  const DebugUnit* unit1 = session->findUnit(1);
  REQUIRE(unit1 != nullptr);
  REQUIRE_FALSE(unit1->candidate);
  {
    ModdedApplication reloaded(DATA_DIR / "staging", "reloaded");
    REQUIRE(reloaded.hasDebugSession());
    const DebugSession* reloaded_session = reloaded.debugSession();
    REQUIRE(reloaded_session != nullptr);
    REQUIRE(reloaded_session->profileIndex() == app.currentProfile());
    REQUIRE(reloaded_session->units().size() == session->units().size());
  }

  app.applyDebugSessionConfig({ 0 });
  auto loadorder = app.getLoadorder(0);
  auto statusOf = [&loadorder](int mod_id)
  {
    auto iter = std::find_if(loadorder.begin(),
                             loadorder.end(),
                             [mod_id](const auto& item) { return std::get<0>(item) == mod_id; });
    REQUIRE(iter != loadorder.end());
    return std::get<1>(*iter);
  };
  REQUIRE(statusOf(0));
  REQUIRE_FALSE(statusOf(1));
  REQUIRE_FALSE(statusOf(2));

  app.restoreDebugSessionState();
  loadorder = app.getLoadorder(0);
  REQUIRE(statusOf(0));
  REQUIRE_FALSE(statusOf(1));
  REQUIRE(statusOf(2));

  app.addSuspectTagToMods({ 2 });
  auto mod_info = app.getModInfo();
  auto mod2 = std::find_if(mod_info.begin(),
                          mod_info.end(),
                           [](const auto& mod) { return mod.mod.id == 2; });
  REQUIRE(mod2 != mod_info.end());
  REQUIRE(std::find(mod2->manual_tags.begin(), mod2->manual_tags.end(), "Suspect") !=
          mod2->manual_tags.end());
  auto mod1 = std::find_if(mod_info.begin(),
                          mod_info.end(),
                           [](const auto& mod) { return mod.mod.id == 1; });
  REQUIRE(mod1 != mod_info.end());
  REQUIRE(std::find(mod1->manual_tags.begin(), mod1->manual_tags.end(), "Suspect") ==
          mod1->manual_tags.end());

  app.clearDebugSession();
  REQUIRE_FALSE(app.hasDebugSession());
  REQUIRE_FALSE(sfs::exists(DATA_DIR / "staging" / ModdedApplication::DEBUG_SESSION_FILE_NAME));
}

TEST_CASE("Debug sessions load cached Nexus requirements as dependencies", "[app]")
{
  resetStagingDir();
  resetAppDir();
  ModdedApplication app(DATA_DIR / "staging", "test");
  app.addDeployer({ DeployerFactory::SIMPLEDEPLOYER, "depl0", DATA_DIR / "app", Deployer::hard_link });
  ImportModInfo info;
  info.version = "1.0";
  info.installer = Installer::SIMPLEINSTALLER;
  info.deployers = { 0 };
  info.installer_flags = INSTALLER_FLAGS;
  info.root_level = 0;
  info.name = "mod 0";
  info.current_path = DATA_DIR / "source" / "mod0.tar.gz";
  app.installMod(info);
  info.name = "mod 1";
  info.current_path = DATA_DIR / "source" / "mod1.zip";
  app.installMod(info);
  app.setModSources(
    0, "", "https://www.nexusmods.com/skyrimspecialedition/mods/100");
  app.setModSources(
    1, "", "https://www.nexusmods.com/skyrimspecialedition/mods/200");

  Json::Value cache;
  cache["mods"]["skyrimspecialedition/100"]["game_id"] = 1704;
  cache["mods"]["skyrimspecialedition/100"]["mod_name"] = "mod 0";
  cache["mods"]["skyrimspecialedition/100"]["requirements"] = Json::Value(Json::arrayValue);
  cache["mods"]["skyrimspecialedition/200"]["game_id"] = 1704;
  cache["mods"]["skyrimspecialedition/200"]["mod_name"] = "mod 1";
  cache["mods"]["skyrimspecialedition/200"]["requirements"][0]["modId"] = 100;
  cache["mods"]["skyrimspecialedition/200"]["requirements"][0]["gameId"] = 1704;
  cache["mods"]["skyrimspecialedition/200"]["requirements"][0]["modName"] = "mod 0";
  cache["mods"]["skyrimspecialedition/200"]["requirements"][0]["url"] = "";
  cache["mods"]["skyrimspecialedition/200"]["requirements"][0]["externalRequirement"] = false;
  cache["mods"]["skyrimspecialedition/200"]["requirements"][0]["notes"] = "";
  {
    std::ofstream file(DATA_DIR / "staging" / ".nexus_requirements_cache.json",
                       std::fstream::binary);
    file << cache;
  }

  struct ApiKeyReset
  {
    ~ApiKeyReset() { nexus::Api::setApiKey(""); }
  } api_key_reset;
  nexus::Api::setApiKey("test-key");

  app.startDebugSession();
  const DebugSession* session = app.debugSession();
  REQUIRE(session != nullptr);
  const DebugUnit* unit0 = session->findUnit(0);
  const DebugUnit* unit1 = session->findUnit(1);
  REQUIRE(unit0 != nullptr);
  REQUIRE(unit1 != nullptr);
  REQUIRE(unit1->dependencies.size() == 1);
  REQUIRE(unit1->dependencies[0].root_mod_id == 0);
  REQUIRE(unit1->dependencies[0].name == "mod 0");
  REQUIRE(unit1->dependencies[0].source == "Nexus requirement");
  app.clearDebugSession();
}
