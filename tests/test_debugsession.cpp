#include "../src/core/debugsession.h"
#include "test_utils.h"
#include <algorithm>
#include <catch2/catch_test_macros.hpp>
#include <format>
#include <functional>


namespace
{
DebugUnit makeUnit(int root_id, const std::string& name, bool enabled = true)
{
  DebugUnit unit;
  unit.root_mod_id = root_id;
  unit.name = name;
  unit.mod_ids = { root_id };
  unit.bindings.push_back(DebugBinding{ 0, root_id, "", enabled });
  unit.candidate = enabled;
  return unit;
}

std::vector<DebugUnit> makeUnits(int count)
{
  std::vector<DebugUnit> units;
  for(int i = 0; i < count; i++)
    units.push_back(makeUnit(i, std::format("Mod {}", i)));
  return units;
}

DebugSolveResult runSession(DebugSession& session,
                            const std::function<bool(const std::vector<int>&)>& oracle,
                            int max_steps = 10000)
{
  int steps = 0;
  while(true)
  {
    DebugSolveResult status = session.solve();
    if(status.type == DebugSolveResult::Type::Concluded)
      return status;
    REQUIRE(steps++ < max_steps);
    session.addTestResult(status.pending_config, oracle(status.pending_config));
  }
}
} // namespace


TEST_CASE("Debug session finds a single culprit", "[debugsession]")
{
  DebugSession session(makeUnits(8), 0, "Default");
  auto oracle = [](const std::vector<int>& enabled)
  { return std::find(enabled.begin(), enabled.end(), 5) == enabled.end(); };
  DebugSolveResult result = runSession(session, oracle);
  REQUIRE(result.type == DebugSolveResult::Type::Concluded);
  REQUIRE_THAT(result.conclusion.suspects, Catch::Matchers::Equals(std::vector<int>{ 5 }));
  REQUIRE(result.conclusion.working.size() == 7);
  REQUIRE(std::find(result.conclusion.working.begin(), result.conclusion.working.end(), 5) ==
          result.conclusion.working.end());
  REQUIRE(result.conclusion.interactions.size() == 1);
  REQUIRE(result.conclusion.interactions[0].suspect_root == 5);
  REQUIRE(result.conclusion.interactions[0].partner_roots.empty());
  REQUIRE(result.conclusion.interactions[0].standalone);
  REQUIRE(session.tests().size() <= 12);
}

TEST_CASE("Debug session finds multiple independent culprits", "[debugsession]")
{
  DebugSession session(makeUnits(8), 0, "Default");
  auto oracle = [](const std::vector<int>& enabled)
  {
    for(int culprit : { 2, 6 })
    {
      if(std::find(enabled.begin(), enabled.end(), culprit) != enabled.end())
        return false;
    }
    return true;
  };
  DebugSolveResult result = runSession(session, oracle);
  REQUIRE(result.conclusion.suspects.size() == 2);
  REQUIRE(std::find(result.conclusion.suspects.begin(), result.conclusion.suspects.end(), 2) !=
          result.conclusion.suspects.end());
  REQUIRE(std::find(result.conclusion.suspects.begin(), result.conclusion.suspects.end(), 6) !=
          result.conclusion.suspects.end());
  REQUIRE(result.conclusion.working.size() == 6);
  REQUIRE(result.conclusion.interactions.size() == 2);
  for(const auto& interaction : result.conclusion.interactions)
  {
    REQUIRE(interaction.standalone);
    REQUIRE(interaction.partner_roots.empty());
  }
}

TEST_CASE("Debug session reports pairwise interactions", "[debugsession]")
{
  DebugSession session(makeUnits(6), 0, "Default");
  auto oracle = [](const std::vector<int>& enabled)
  {
    const bool has_1 = std::find(enabled.begin(), enabled.end(), 1) != enabled.end();
    const bool has_3 = std::find(enabled.begin(), enabled.end(), 3) != enabled.end();
    return !(has_1 && has_3);
  };
  DebugSolveResult result = runSession(session, oracle);
  REQUIRE(result.conclusion.suspects.size() == 1);
  const int suspect = result.conclusion.suspects[0];
  REQUIRE((suspect == 1 || suspect == 3));
  const int partner = suspect == 1 ? 3 : 1;
  REQUIRE(result.conclusion.working.size() == 5);
  REQUIRE(result.conclusion.interactions.size() == 1);
  REQUIRE(result.conclusion.interactions[0].suspect_root == suspect);
  REQUIRE_THAT(result.conclusion.interactions[0].partner_roots,
               Catch::Matchers::Equals(std::vector<int>{ partner }));
  REQUIRE_FALSE(result.conclusion.interactions[0].standalone);

  const std::string report =
    session.createReport(result.conclusion, "Test App", "2026-01-01 00:00:00");
  REQUIRE(report.starts_with("5 mods known good."));
  REQUIRE(report.find("Suspect mods") != std::string::npos);
  REQUIRE(report.find(std::format("Mod {}", suspect)) != std::string::npos);
  REQUIRE(report.find("Other mods implicated in interactions") != std::string::npos);
  REQUIRE(report.find(std::format("Mod {}", partner)) != std::string::npos);
  REQUIRE(report.find("the game failed (failing combination:") != std::string::npos);
}

TEST_CASE("Debug session detects that no working configuration exists", "[debugsession]")
{
  DebugSession session(makeUnits(3), 0, "Default");
  auto oracle = [](const std::vector<int>&) { return false; };
  DebugSolveResult result = runSession(session, oracle);
  REQUIRE(result.conclusion.no_solution);
  REQUIRE(result.conclusion.suspects.empty());
  REQUIRE(result.conclusion.working.empty());
}

TEST_CASE("Debug session handles no candidate mods", "[debugsession]")
{
  std::vector<DebugUnit> units = { makeUnit(1, "Disabled", false), makeUnit(2, "Also Disabled", false) };
  DebugSession session(units, 0, "Default");
  DebugSolveResult result = session.solve();
  REQUIRE(result.type == DebugSolveResult::Type::Concluded);
  REQUIRE(result.conclusion.no_candidates);
  REQUIRE_FALSE(session.hasCandidateUnits());
}

TEST_CASE("Debug session excludes initially disabled mods", "[debugsession]")
{
  std::vector<DebugUnit> units = makeUnits(4);
  units[2].candidate = false;
  units[2].bindings[0].initial_enabled = false;
  DebugSession session(units, 0, "Default");
  auto oracle = [](const std::vector<int>& enabled)
  { return std::find(enabled.begin(), enabled.end(), 3) == enabled.end(); };
  DebugSolveResult result = runSession(session, oracle);
  REQUIRE_THAT(result.conclusion.suspects, Catch::Matchers::Equals(std::vector<int>{ 3 }));
  REQUIRE(result.conclusion.working.size() == 2);
  REQUIRE(std::find(result.conclusion.working.begin(), result.conclusion.working.end(), 2) ==
          result.conclusion.working.end());
  // Two candidates plus one candidate culprit; the initially disabled mod is excluded.
  const std::string report = session.createReport(result.conclusion, "App", "time");
  REQUIRE(report.starts_with("2 mods known good."));
  REQUIRE(report.find("Mod 2 (ID 2)") != std::string::npos);
}

TEST_CASE("Debug session can be serialized and resumed", "[debugsession]")
{
  DebugSession session(makeUnits(7), 3, "My Profile");
  auto oracle = [](const std::vector<int>& enabled)
  { return std::find(enabled.begin(), enabled.end(), 4) == enabled.end(); };
  int steps = 0;
  while(true)
  {
    DebugSolveResult status = session.solve();
    if(status.type == DebugSolveResult::Type::Concluded)
    {
      REQUIRE_THAT(status.conclusion.suspects, Catch::Matchers::Equals(std::vector<int>{ 4 }));
      break;
    }
    REQUIRE(steps++ < 100);
    session.addTestResult(status.pending_config, oracle(status.pending_config));
    Json::Value json = session.toJson();
    DebugSession restored = DebugSession::fromJson(json);
    REQUIRE(restored.units().size() == session.units().size());
    REQUIRE(restored.tests().size() == session.tests().size());
    REQUIRE(restored.profileIndex() == 3);
    REQUIRE(restored.profileName() == "My Profile");
    session = std::move(restored);
  }
}

namespace
{
DebugDependency makeDependency(int root_id, const std::string& name, const std::string& source)
{
  DebugDependency dependency;
  dependency.root_mod_id = root_id;
  dependency.name = name;
  dependency.source = source;
  return dependency;
}
} // namespace

TEST_CASE("Debug session handles missing dependency crashes without false suspects", "[debugsession]")
{
  std::vector<DebugUnit> units = makeUnits(3);
  // Mod 1 depends on mod 0. Mod 2 is the real culprit.
  units[1].dependencies.push_back(makeDependency(0, "Mod 0", "Nexus requirement"));
  DebugSession session(std::move(units), 0, "Default");
  auto oracle = [](const std::vector<int>& enabled)
  {
    const bool has_d = std::find(enabled.begin(), enabled.end(), 2) != enabled.end();
    const bool has_a = std::find(enabled.begin(), enabled.end(), 0) != enabled.end();
    const bool has_c = std::find(enabled.begin(), enabled.end(), 1) != enabled.end();
    return !(has_d || (has_c && !has_a));
  };
  DebugSolveResult result = runSession(session, oracle);
  REQUIRE(result.conclusion.suspects == std::vector<int>{ 2 });
  REQUIRE(result.conclusion.working == std::vector<int>{ 0, 1 });
  for(const auto& test : session.tests())
  {
    const bool has_c = std::find(test.enabled.begin(), test.enabled.end(), 1) != test.enabled.end();
    const bool has_a = std::find(test.enabled.begin(), test.enabled.end(), 0) != test.enabled.end();
    REQUIRE((!has_c || has_a));
  }
}

TEST_CASE("Debug session disables dependents of a suspect dependency", "[debugsession]")
{
  std::vector<DebugUnit> units = makeUnits(3);
  // Mod 1 depends on mod 0. Mod 0 is the culprit.
  units[1].dependencies.push_back(makeDependency(0, "Mod 0", "Plugin master"));
  DebugSession session(std::move(units), 0, "Default");
  auto oracle = [](const std::vector<int>& enabled)
  { return std::find(enabled.begin(), enabled.end(), 0) == enabled.end(); };
  DebugSolveResult result = runSession(session, oracle);
  REQUIRE(result.conclusion.suspects == std::vector<int>{ 0, 1 });
  REQUIRE(result.conclusion.working == std::vector<int>{ 2 });
  const std::string report = session.createReport(result.conclusion, "App", "time");
  REQUIRE(report.find("requires Mod 0 (ID 0) (Plugin master), which is also a suspect.") !=
          std::string::npos);
}

TEST_CASE("Debug session keeps dependencies enabled when a dependent is suspect", "[debugsession]")
{
  std::vector<DebugUnit> units = makeUnits(3);
  units[1].dependencies.push_back(makeDependency(0, "Mod 0", "Nexus requirement"));
  DebugSession session(std::move(units), 0, "Default");
  auto oracle = [](const std::vector<int>& enabled)
  { return std::find(enabled.begin(), enabled.end(), 1) == enabled.end(); };
  DebugSolveResult result = runSession(session, oracle);
  REQUIRE(result.conclusion.suspects == std::vector<int>{ 1 });
  REQUIRE(result.conclusion.working == std::vector<int>{ 0, 2 });
}

TEST_CASE("Debug session reports excluded and missing dependencies", "[debugsession]")
{
  std::vector<DebugUnit> units = makeUnits(4);
  units[0].candidate = false;
  units[0].bindings[0].initial_enabled = false;
  // Mod 1 depends on excluded mod 0 and on a missing mod.
  units[1].dependencies.push_back(makeDependency(0, "Mod 0", "Nexus requirement"));
  units[1].dependencies.push_back(makeDependency(-1, "Missing Master", "Plugin master"));
  DebugSession session(std::move(units), 0, "Default");
  auto oracle = [](const std::vector<int>& enabled)
  { return std::find(enabled.begin(), enabled.end(), 1) == enabled.end(); };
  DebugSolveResult result = runSession(session, oracle);
  REQUIRE(result.conclusion.suspects == std::vector<int>{ 1 });
  const std::string report = session.createReport(result.conclusion, "App", "time");
  REQUIRE(report.find("requires Mod 0 (ID 0) (Nexus requirement), which was disabled before the "
                      "session.") != std::string::npos);
  REQUIRE(report.find("requires Missing Master (Plugin master), which is not installed.") !=
          std::string::npos);
}

TEST_CASE("Debug session interaction analysis does not blame forced dependencies", "[debugsession]")
{
  std::vector<DebugUnit> units = makeUnits(4);
  // Mod 3 depends on mod 0. Mod 3 conflicts with mod 1.
  units[3].dependencies.push_back(makeDependency(0, "Mod 0", "Nexus requirement"));
  DebugSession session(std::move(units), 0, "Default");
  auto oracle = [](const std::vector<int>& enabled)
  {
    const bool has_s = std::find(enabled.begin(), enabled.end(), 3) != enabled.end();
    const bool has_b = std::find(enabled.begin(), enabled.end(), 1) != enabled.end();
    const bool has_dep = std::find(enabled.begin(), enabled.end(), 0) != enabled.end();
    return !(has_s && (has_b || !has_dep));
  };
  DebugSolveResult result = runSession(session, oracle);
  REQUIRE(result.conclusion.suspects == std::vector<int>{ 3 });
  REQUIRE(result.conclusion.working == std::vector<int>{ 0, 1, 2 });
  REQUIRE(result.conclusion.interactions.size() == 1);
  REQUIRE(result.conclusion.interactions[0].partner_roots == std::vector<int>{ 1 });
  REQUIRE_FALSE(result.conclusion.interactions[0].standalone);
}

TEST_CASE("Debug session serializes dependencies", "[debugsession]")
{
  std::vector<DebugUnit> units = makeUnits(2);
  units[1].dependencies.push_back(makeDependency(0, "Mod 0", "Plugin master"));
  DebugSession session(std::move(units), 0, "Default");
  Json::Value json = session.toJson();
  DebugSession restored = DebugSession::fromJson(json);
  REQUIRE(restored.units().size() == 2);
  REQUIRE(restored.units()[1].dependencies.size() == 1);
  REQUIRE(restored.units()[1].dependencies[0].root_mod_id == 0);
  REQUIRE(restored.units()[1].dependencies[0].name == "Mod 0");
  REQUIRE(restored.units()[1].dependencies[0].source == "Plugin master");
}
