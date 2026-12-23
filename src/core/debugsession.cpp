#include "debugsession.h"
#include <algorithm>
#include <format>
#include <map>
#include <set>
#include <sstream>


namespace
{
using Config = std::vector<int>;

Config normaliseConfig(Config config)
{
  std::sort(config.begin(), config.end());
  config.erase(std::unique(config.begin(), config.end()), config.end());
  return config;
}

Config unionConfig(const Config& first, const Config& second)
{
  Config result = first;
  result.insert(result.end(), second.begin(), second.end());
  return normaliseConfig(std::move(result));
}

Config differenceConfig(const Config& left, const Config& right)
{
  Config result;
  result.reserve(left.size());
  for(int id : left)
  {
    if(std::find(right.begin(), right.end(), id) == right.end())
      result.push_back(id);
  }
  return result;
}

Config addToConfig(const Config& config, int id)
{
  Config result = config;
  result.push_back(id);
  return normaliseConfig(std::move(result));
}

bool containsId(const Config& config, int id)
{
  return std::find(config.begin(), config.end(), id) != config.end();
}

std::vector<Config> splitIntoChunks(const Config& config, int num_chunks)
{
  std::vector<Config> chunks;
  if(num_chunks <= 0 || config.empty())
    return chunks;
  const int effective_chunks = std::min<int>(num_chunks, config.size());
  chunks.reserve(effective_chunks);
  for(int i = 0; i < effective_chunks; i++)
  {
    const size_t start = static_cast<size_t>(i) * config.size() / effective_chunks;
    const size_t end = static_cast<size_t>(i + 1) * config.size() / effective_chunks;
    chunks.emplace_back(config.begin() + start, config.begin() + end);
  }
  return chunks;
}

/*!
 * \brief Thrown when the solver needs a test result that is not in the history.
 */
struct NeedTest
{
  /*! \brief Configuration that needs to be tested. */
  Config config;
  /*! \brief True if the test belongs to interaction analysis. */
  bool interaction_phase = false;
  /*! \brief Suspect root id being analyzed. */
  int suspect_root = -1;
};

/*!
 * \brief Oracle backed by the session's recorded test history.
 */
class HistoryOracle
{
public:
  HistoryOracle(const std::vector<DebugTest>& tests, Config all_candidates) :
    all_candidates_(std::move(all_candidates))
  {
    for(const auto& test : tests)
      cache_[normaliseConfig(test.enabled)] = test.worked;
  }

  /*!
   * \brief Returns the result for the given configuration.
   * \throws NeedTest If the configuration has not been tested yet.
   */
  bool test(Config config) const
  {
    config = normaliseConfig(std::move(config));
    auto iter = cache_.find(config);
    if(iter != cache_.end())
      return iter->second;
    // Starting configuration is assumed to be broken; testing it again would be redundant.
    if(config == all_candidates_)
      return false;
    throw NeedTest{ std::move(config), interaction_phase, suspect_root };
  }

  /*! \brief Context attached to the next requested test. */
  mutable bool interaction_phase = false;
  /*! \brief Suspect context attached to the next requested test. */
  mutable int suspect_root = -1;

private:
  /*! \brief Cached results by normalized configuration. */
  std::map<Config, bool> cache_;
  /*! \brief Sorted root ids of all candidate units. */
  Config all_candidates_;
};

/*!
 * \brief Dependency index used to keep tested configurations dependency-closed.
 */
class SolverContext
{
public:
  SolverContext(const std::vector<DebugUnit>& units) : units_(units)
  {
    for(const auto& unit : units_)
    {
      units_by_root_[unit.root_mod_id] = &unit;
      if(unit.candidate)
        all_candidates_.push_back(unit.root_mod_id);
    }
    std::sort(all_candidates_.begin(), all_candidates_.end());
  }

  /*! \brief Getter for all candidate roots, sorted. */
  const Config& allCandidates() const
  {
    return all_candidates_;
  }

  /*!
   * \brief Returns the unit with the given root id, or nullptr if not found.
   * \param root_mod_id Target root id.
   */
  const DebugUnit* findUnit(int root_mod_id) const
  {
    auto iter = units_by_root_.find(root_mod_id);
    if(iter == units_by_root_.end())
      return nullptr;
    return iter->second;
  }

  /*!
   * \brief Returns the closure of one candidate unit and all its candidate dependencies.
   * \param root_mod_id Candidate root id.
   */
  const Config& unitClosure(int root_mod_id)
  {
    auto cached = closure_cache_.find(root_mod_id);
    if(cached != closure_cache_.end())
      return cached->second;
    Config closure;
    std::set<int> visited;
    Config pending{ root_mod_id };
    while(!pending.empty())
    {
      const int current = pending.back();
      pending.pop_back();
      if(!visited.insert(current).second)
        continue;
      const DebugUnit* unit = findUnit(current);
      if(unit == nullptr || !unit->candidate)
        continue;
      closure.push_back(current);
      for(const auto& dependency : unit->dependencies)
      {
        if(dependency.root_mod_id == -1)
          continue;
        const DebugUnit* required_unit = findUnit(dependency.root_mod_id);
        if(required_unit != nullptr && required_unit->candidate)
          pending.push_back(dependency.root_mod_id);
      }
    }
    std::sort(closure.begin(), closure.end());
    auto inserted = closure_cache_.emplace(root_mod_id, std::move(closure));
    return inserted.first->second;
  }

  /*!
   * \brief Expands a configuration so every enabled candidate includes all dependencies.
   *
   * Dependencies which are not candidate units (missing or disabled before the session) are
   * never enabled.
   * \param config Configuration to expand.
   */
  Config close(Config config)
  {
    Config result;
    for(int root : config)
    {
      const DebugUnit* unit = findUnit(root);
      if(unit == nullptr || !unit->candidate)
        continue;
      result = unionConfig(result, unitClosure(root));
    }
    return result;
  }

private:
  /*! \brief All units in the session. */
  const std::vector<DebugUnit>& units_;
  /*! \brief Lookup map from root mod id to unit. */
  std::map<int, const DebugUnit*> units_by_root_;
  /*! \brief Sorted candidate root ids. */
  Config all_candidates_;
  /*! \brief Cached dependency closures per candidate root. */
  std::map<int, Config> closure_cache_;
};

/*!
 * \brief Finds a maximal dependency-closed working set by recursively trying to add units.
 *
 * A group that works is added in one step. A group that fails is split into halves so
 * individual good mods can still be added. Enabling a unit also enables its candidate
 * dependencies, so configurations never contain a mod without a required dependency.
 */
Config maximizeWorkingSet(HistoryOracle& oracle, SolverContext& context, Config working, Config todo)
{
  todo = differenceConfig(todo, working);
  if(todo.empty())
    return working;
  if(todo.size() == 1)
  {
    Config candidate = context.close(unionConfig(working, Config{ todo.front() }));
    if(oracle.test(candidate))
      return candidate;
    return working;
  }
  const size_t mid = (todo.size() + 1) / 2;
  Config first(todo.begin(), todo.begin() + mid);
  Config second(todo.begin() + mid, todo.end());
  Config with_first = context.close(unionConfig(working, first));
  Config added = differenceConfig(with_first, working);
  if(oracle.test(with_first))
  {
    Config remaining = differenceConfig(todo, added);
    return maximizeWorkingSet(oracle, context, with_first, remaining);
  }
  Config working_after_first = maximizeWorkingSet(oracle, context, working, first);
  return maximizeWorkingSet(oracle, context, working_after_first, second);
}

/*!
 * \brief Finds a small subset of known-good units that fails together with a suspect.
 *
 * Uses delta debugging on the known-good set while keeping the suspect and its required
 * dependencies enabled. Returns an empty vector if the suspect fails without any additional
 * known-good mods.
 */
Config minimizeInteractionPartners(HistoryOracle& oracle,
                                   SolverContext& context,
                                   int suspect,
                                   const Config& known_good)
{
  Config forced = context.unitClosure(suspect);
  Config candidates = differenceConfig(known_good, forced);
  auto makeConfig = [&context, &forced](const Config& subset)
  { return context.close(unionConfig(forced, subset)); };

  if(candidates.empty())
    return {};

  int granularity = 2;
  while(true)
  {
    if(candidates.empty())
      return {};
    if(candidates.size() == 1)
    {
      if(!oracle.test(makeConfig({})))
        return {};
      Config actual = makeConfig(candidates);
      return differenceConfig(actual, forced);
    }
    granularity = std::min<int>(granularity, candidates.size());
    auto chunks = splitIntoChunks(candidates, granularity);
    bool reduced = false;

    for(const auto& chunk : chunks)
    {
      Config smaller = differenceConfig(candidates, chunk);
      if(oracle.test(makeConfig(smaller)))
        continue;
      candidates = std::move(smaller);
      granularity = std::max(2, granularity - 1);
      reduced = true;
      break;
    }
    if(reduced)
      continue;

    for(const auto& chunk : chunks)
    {
      if(chunk.size() == candidates.size())
        continue;
      if(oracle.test(makeConfig(chunk)))
        continue;
      candidates = chunk;
      granularity = 2;
      reduced = true;
      break;
    }
    if(reduced)
      continue;

    if(granularity >= candidates.size())
    {
      Config actual = makeConfig(candidates);
      return differenceConfig(actual, forced);
    }
    granularity = std::min<int>(candidates.size(), granularity * 2);
  }
}

std::string unitLabel(const DebugUnit* unit, int root_id)
{
  if(unit == nullptr)
    return std::format("Unknown mod (ID {})", root_id);
  return std::format("{} (ID {})", unit->name, unit->root_mod_id);
}
} // namespace


Json::Value DebugBinding::toJson() const
{
  Json::Value json;
  json["deployer_id"] = deployer_id;
  json["mod_id"] = mod_id;
  json["plugin_name"] = plugin_name;
  json["initial_enabled"] = initial_enabled;
  return json;
}

DebugBinding DebugBinding::fromJson(const Json::Value& json)
{
  DebugBinding binding;
  binding.deployer_id = json["deployer_id"].asInt();
  binding.mod_id = json["mod_id"].asInt();
  binding.plugin_name = json["plugin_name"].asString();
  binding.initial_enabled = json["initial_enabled"].asBool();
  return binding;
}

Json::Value DebugDependency::toJson() const
{
  Json::Value json;
  json["root_mod_id"] = root_mod_id;
  json["name"] = name;
  json["source"] = source;
  return json;
}

DebugDependency DebugDependency::fromJson(const Json::Value& json)
{
  DebugDependency dependency;
  dependency.root_mod_id = json["root_mod_id"].asInt();
  dependency.name = json["name"].asString();
  dependency.source = json["source"].asString();
  return dependency;
}

Json::Value DebugUnit::toJson() const
{
  Json::Value json;
  json["root_mod_id"] = root_mod_id;
  json["name"] = name;
  json["candidate"] = candidate;
  for(size_t i = 0; i < mod_ids.size(); i++)
    json["mod_ids"][static_cast<int>(i)] = mod_ids[i];
  for(size_t i = 0; i < bindings.size(); i++)
    json["bindings"][static_cast<int>(i)] = bindings[i].toJson();
  for(size_t i = 0; i < dependencies.size(); i++)
    json["dependencies"][static_cast<int>(i)] = dependencies[i].toJson();
  return json;
}

DebugUnit DebugUnit::fromJson(const Json::Value& json)
{
  DebugUnit unit;
  unit.root_mod_id = json["root_mod_id"].asInt();
  unit.name = json["name"].asString();
  unit.candidate = json["candidate"].asBool();
  if(json.isMember("mod_ids"))
  {
    for(const auto& mod_id : json["mod_ids"])
      unit.mod_ids.push_back(mod_id.asInt());
  }
  if(json.isMember("bindings"))
  {
    for(const auto& binding : json["bindings"])
      unit.bindings.push_back(DebugBinding::fromJson(binding));
  }
  if(json.isMember("dependencies"))
  {
    for(const auto& dependency : json["dependencies"])
      unit.dependencies.push_back(DebugDependency::fromJson(dependency));
  }
  return unit;
}

Json::Value DebugTest::toJson() const
{
  Json::Value json;
  json["worked"] = worked;
  for(size_t i = 0; i < enabled.size(); i++)
    json["enabled"][static_cast<int>(i)] = enabled[i];
  return json;
}

DebugTest DebugTest::fromJson(const Json::Value& json)
{
  DebugTest test;
  test.worked = json["worked"].asBool();
  if(json.isMember("enabled"))
  {
    for(const auto& id : json["enabled"])
      test.enabled.push_back(id.asInt());
  }
  test.enabled = normaliseConfig(test.enabled);
  return test;
}

DebugSession::DebugSession(std::vector<DebugUnit> units,
                           int profile_index,
                           std::string profile_name) :
  units_(std::move(units)), profile_index_(profile_index), profile_name_(std::move(profile_name))
{}

const std::vector<DebugUnit>& DebugSession::units() const
{
  return units_;
}

const std::vector<DebugTest>& DebugSession::tests() const
{
  return tests_;
}

int DebugSession::profileIndex() const
{
  return profile_index_;
}

const std::string& DebugSession::profileName() const
{
  return profile_name_;
}

bool DebugSession::hasCandidateUnits() const
{
  return std::any_of(units_.begin(), units_.end(), [](const auto& unit) { return unit.candidate; });
}

std::vector<int> DebugSession::candidateRoots() const
{
  std::vector<int> roots;
  for(const auto& unit : units_)
  {
    if(unit.candidate)
      roots.push_back(unit.root_mod_id);
  }
  std::sort(roots.begin(), roots.end());
  return roots;
}

int DebugSession::candidateModCount() const
{
  int count = 0;
  for(const auto& unit : units_)
  {
    if(unit.candidate)
      count += static_cast<int>(unit.mod_ids.size());
  }
  return count;
}

int DebugSession::enabledModCount(const std::vector<int>& enabled_roots) const
{
  int count = 0;
  for(int root : enabled_roots)
  {
    const auto* unit = findUnit(root);
    if(unit != nullptr && unit->candidate)
      count += static_cast<int>(unit->mod_ids.size());
  }
  return count;
}

const DebugUnit* DebugSession::findUnit(int root_mod_id) const
{
  auto iter = std::find_if(units_.begin(),
                           units_.end(),
                           [root_mod_id](const auto& unit)
                           { return unit.root_mod_id == root_mod_id; });
  if(iter == units_.end())
    return nullptr;
  return &(*iter);
}

void DebugSession::addTestResult(const std::vector<int>& enabled, bool worked)
{
  DebugTest test;
  test.enabled = normaliseConfig(enabled);
  test.worked = worked;
  tests_.push_back(std::move(test));
}

DebugSolveResult DebugSession::solve() const
{
  DebugSolveResult result;
  SolverContext context(units_);
  const Config& all_candidates = context.allCandidates();
  if(all_candidates.empty())
  {
    result.type = DebugSolveResult::Type::Concluded;
    result.conclusion.no_candidates = true;
    return result;
  }

  HistoryOracle oracle(tests_, all_candidates);
  try
  {
    Config working = maximizeWorkingSet(oracle, context, {}, all_candidates);
    if(working.empty() && !oracle.test({}))
    {
      result.type = DebugSolveResult::Type::Concluded;
      result.conclusion.no_solution = true;
      return result;
    }

    DebugConclusion conclusion;
    conclusion.working = working;
    for(int root : all_candidates)
    {
      if(!containsId(working, root))
        conclusion.suspects.push_back(root);
    }
    for(int suspect : conclusion.suspects)
    {
      oracle.interaction_phase = true;
      oracle.suspect_root = suspect;
      Config partners = minimizeInteractionPartners(oracle, context, suspect, working);
      DebugInteraction interaction;
      interaction.suspect_root = suspect;
      interaction.partner_roots = std::move(partners);
      interaction.standalone = interaction.partner_roots.empty();
      conclusion.interactions.push_back(std::move(interaction));
    }
    result.type = DebugSolveResult::Type::Concluded;
    result.conclusion = std::move(conclusion);
    return result;
  }
  catch(NeedTest& need_test)
  {
    result.type = DebugSolveResult::Type::NeedsTest;
    result.pending_config = std::move(need_test.config);
    result.interaction_phase = need_test.interaction_phase;
    result.suspect_root = need_test.suspect_root;
    return result;
  }
}

std::string DebugSession::createReport(const DebugConclusion& conclusion,
                                       const std::string& app_name,
                                       const std::string& timestamp) const
{
  std::ostringstream out;
  int known_good_mods = 0;
  for(int root : conclusion.working)
  {
    const auto* unit = findUnit(root);
    if(unit != nullptr && unit->candidate)
      known_good_mods += static_cast<int>(unit->mod_ids.size());
  }
  out << known_good_mods << " mods known good.\n\n";

  if(conclusion.no_solution)
  {
    out << "No suspect could be identified: the game still failed with all candidate mods "
           "disabled.\n\n";
  }
  else if(conclusion.no_candidates)
  {
    out << "No enabled mods were found to test.\n\n";
  }

  out << "Suspect mods (left disabled and tagged \"Suspect\"):\n";
  if(conclusion.suspects.empty())
    out << "- None.\n";
  else
  {
    for(int root : conclusion.suspects)
    {
      const auto* unit = findUnit(root);
      out << "- " << unitLabel(unit, root);
      if(unit != nullptr && unit->mod_ids.size() > 1)
      {
        out << " (split into mod IDs";
        for(int mod_id : unit->mod_ids)
          out << " " << mod_id;
        out << ")";
      }
      const auto interaction = std::find_if(
        conclusion.interactions.begin(),
        conclusion.interactions.end(),
        [root](const auto& item) { return item.suspect_root == root; });
      if(interaction != conclusion.interactions.end() && interaction->standalone)
        out << " [game failed with all unrelated candidate mods disabled]";
      out << "\n";
    }
  }
  out << "\n";

  out << "Other mods implicated in interactions:\n";
  std::map<int, std::vector<std::string>> partner_notes;
  for(const auto& interaction : conclusion.interactions)
  {
    if(interaction.partner_roots.empty())
      continue;
    const auto* suspect_unit = findUnit(interaction.suspect_root);
    std::vector<int> combination_roots = interaction.partner_roots;
    combination_roots.push_back(interaction.suspect_root);
    std::sort(combination_roots.begin(), combination_roots.end());
    combination_roots.erase(std::unique(combination_roots.begin(), combination_roots.end()),
                            combination_roots.end());
    std::string combination;
    for(size_t i = 0; i < combination_roots.size(); i++)
    {
      if(i > 0)
        combination += ", ";
      combination += unitLabel(findUnit(combination_roots[i]), combination_roots[i]);
    }
    for(int partner : interaction.partner_roots)
    {
      partner_notes[partner].push_back(
        std::format("When enabled together with suspect {}, the game failed (failing "
                    "combination: {}).",
                    unitLabel(suspect_unit, interaction.suspect_root),
                    combination));
    }
  }
  if(partner_notes.empty())
    out << "- None.\n";
  else
  {
    for(const auto& [partner, notes] : partner_notes)
    {
      const auto* unit = findUnit(partner);
      out << "- " << unitLabel(unit, partner) << ":\n";
      for(const auto& note : notes)
        out << "    " << note << "\n";
    }
  }
  out << "\n";

  std::vector<std::string> dependency_notes;
  auto dependencyDescription = [this](const DebugDependency& dependency)
  {
    std::string name = dependency.name;
    if(dependency.root_mod_id != -1)
    {
      const auto* required_unit = findUnit(dependency.root_mod_id);
      if(required_unit != nullptr)
        name = unitLabel(required_unit, dependency.root_mod_id);
    }
    if(!dependency.source.empty())
      name += std::format(" ({})", dependency.source);
    return name;
  };
  for(const auto& unit : units_)
  {
    if(!unit.candidate)
      continue;
    const bool is_suspect = containsId(conclusion.suspects, unit.root_mod_id);
    const bool is_working = containsId(conclusion.working, unit.root_mod_id);
    if(!is_suspect && !is_working)
      continue;
    for(const auto& dependency : unit.dependencies)
    {
      if(dependency.root_mod_id == -1)
      {
        dependency_notes.push_back(std::format("{} requires {}, which is not installed.",
                                               unitLabel(&unit, unit.root_mod_id),
                                               dependencyDescription(dependency)));
        continue;
      }
      const auto* required_unit = findUnit(dependency.root_mod_id);
      if(required_unit == nullptr)
      {
        dependency_notes.push_back(std::format("{} requires {}, which is not installed.",
                                               unitLabel(&unit, unit.root_mod_id),
                                               dependencyDescription(dependency)));
      }
      else if(!required_unit->candidate)
      {
        dependency_notes.push_back(
          std::format("{} requires {}, which was disabled before the session.",
                      unitLabel(&unit, unit.root_mod_id),
                      dependencyDescription(dependency)));
      }
      else if(is_suspect && containsId(conclusion.suspects, dependency.root_mod_id))
      {
        dependency_notes.push_back(
          std::format("{} requires {}, which is also a suspect.",
                      unitLabel(&unit, unit.root_mod_id),
                      dependencyDescription(dependency)));
      }
    }
  }
  out << "Dependency notes:\n";
  if(dependency_notes.empty())
    out << "- None.\n";
  else
  {
    for(const auto& note : dependency_notes)
      out << "- " << note << "\n";
  }
  out << "\n";

  int excluded_mods = 0;
  for(const auto& unit : units_)
  {
    if(!unit.candidate)
      excluded_mods += static_cast<int>(unit.mod_ids.size());
  }
  out << "Mods excluded because they were disabled before the session (" << excluded_mods << "):\n";
  bool has_excluded = false;
  for(const auto& unit : units_)
  {
    if(unit.candidate)
      continue;
    has_excluded = true;
    out << "- " << unitLabel(&unit, unit.root_mod_id) << "\n";
  }
  if(!has_excluded)
    out << "- None.\n";

  out << "\nApplication: " << app_name << "\n";
  out << "Profile: " << profile_name_ << "\n";
  out << "Generated: " << timestamp << "\n";
  out << "Note: Interaction findings come from testing subsets of mods; observed failures may "
         "involve missing prerequisites.\n";
  return out.str();
}

Json::Value DebugSession::toJson() const
{
  Json::Value json;
  json["version"] = 2;
  json["profile_index"] = profile_index_;
  json["profile_name"] = profile_name_;
  for(size_t i = 0; i < units_.size(); i++)
    json["units"][static_cast<int>(i)] = units_[i].toJson();
  for(size_t i = 0; i < tests_.size(); i++)
    json["tests"][static_cast<int>(i)] = tests_[i].toJson();
  return json;
}

DebugSession DebugSession::fromJson(const Json::Value& json)
{
  DebugSession session;
  session.profile_index_ = json.get("profile_index", 0).asInt();
  session.profile_name_ = json.get("profile_name", "").asString();
  if(json.isMember("units"))
  {
    for(const auto& unit : json["units"])
      session.units_.push_back(DebugUnit::fromJson(unit));
  }
  if(json.isMember("tests"))
  {
    for(const auto& test : json["tests"])
      session.tests_.push_back(DebugTest::fromJson(test));
  }
  return session;
}
