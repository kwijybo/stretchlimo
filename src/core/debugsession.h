/*!
 * \file debugsession.h
 * \brief Contains the data structures and solver for assisted 50/50 debugging.
 */

#pragma once

#include <json/json.h>
#include <optional>
#include <string>
#include <vector>


/*!
 * \brief One toggleable mod status binding owned by an installed mod.
 *
 * Non-autonomous deployers are toggled by the mod id. Plugin deployers are toggled by the
 * plugin's name, since plugin rows may disappear while a mod is disabled and reappear on deploy.
 */
struct DebugBinding
{
  /*! \brief Id of the deployer containing this binding. */
  int deployer_id = -1;
  /*! \brief Installed mod id this binding belongs to. */
  int mod_id = -1;
  /*! \brief Plugin file name for PluginDeployer bindings, empty for regular deployers. */
  std::string plugin_name = "";
  /*! \brief Activation status when the session started. */
  bool initial_enabled = false;

  /*! \brief Serializes this binding to JSON. */
  Json::Value toJson() const;
  /*!
   * \brief Deserializes a binding from JSON.
   * \param json Source JSON object.
   */
  static DebugBinding fromJson(const Json::Value& json);
};

/*!
 * \brief A dependency of a debugging unit on another mod or plugin.
 */
struct DebugDependency
{
  /*! \brief Root mod id of the required unit, or -1 if it is not installed. */
  int root_mod_id = -1;
  /*! \brief Display name of the required mod or plugin. */
  std::string name = "";
  /*! \brief Where the dependency information came from, e.g. Nexus requirement or Plugin master. */
  std::string source = "";

  /*! \brief Serializes this dependency to JSON. */
  Json::Value toJson() const;
  /*!
   * \brief Deserializes a dependency from JSON.
   * \param json Source JSON object.
   */
  static DebugDependency fromJson(const Json::Value& json);
};

/*!
 * \brief A single decision unit in a debugging session.
 *
 * Split mods are treated as one unit and always toggled together.
 */
struct DebugUnit
{
  /*! \brief Id of the root installed mod. */
  int root_mod_id = -1;
  /*! \brief Display name of the root mod. */
  std::string name = "";
  /*! \brief Ids of all installed mods in this unit, including split parts. */
  std::vector<int> mod_ids;
  /*! \brief All status bindings of all mods in this unit. */
  std::vector<DebugBinding> bindings;
  /*! \brief Known dependencies of this unit. */
  std::vector<DebugDependency> dependencies;
  /*! \brief True if at least one binding was enabled when the session started. */
  bool candidate = false;

  /*! \brief Serializes this unit to JSON. */
  Json::Value toJson() const;
  /*!
   * \brief Deserializes a unit from JSON.
   * \param json Source JSON object.
   */
  static DebugUnit fromJson(const Json::Value& json);
};

/*!
 * \brief Result of one game test reported by the user.
 */
struct DebugTest
{
  /*! \brief Root ids of all candidate units that were enabled for this test. */
  std::vector<int> enabled;
  /*! \brief True if the user reported that the game worked. */
  bool worked = false;

  /*! \brief Serializes this test to JSON. */
  Json::Value toJson() const;
  /*!
   * \brief Deserializes a test from JSON.
   * \param json Source JSON object.
   */
  static DebugTest fromJson(const Json::Value& json);
};

/*!
 * \brief An observed interaction between a suspect and other mods.
 */
struct DebugInteraction
{
  /*! \brief Root mod id of the suspect. */
  int suspect_root = -1;
  /*! \brief Root ids of known-good mods involved in the failing combination. */
  std::vector<int> partner_roots;
  /*! \brief True if no other mod was needed to reproduce the failure. */
  bool standalone = false;
};

/*!
 * \brief Result of a completed debugging session.
 */
struct DebugConclusion
{
  /*! \brief No working configuration exists: the game failed with all candidate mods disabled. */
  bool no_solution = false;
  /*! \brief There were no enabled mods to test. */
  bool no_candidates = false;
  /*! \brief Root ids of candidate units left enabled. */
  std::vector<int> working;
  /*! \brief Root ids of candidate units left disabled. */
  std::vector<int> suspects;
  /*! \brief Interactions found while analyzing suspects. */
  std::vector<DebugInteraction> interactions;
};

/*!
 * \brief Result of asking the solver for its next step.
 */
struct DebugSolveResult
{
  /*! \brief Type of the result. */
  enum class Type
  {
    /*! \brief The user needs to test the given configuration. */
    NeedsTest,
    /*! \brief The session has concluded. */
    Concluded
  };
  /*! \brief Result type. */
  Type type = Type::NeedsTest;
  /*! \brief Candidate units to enable for the pending test. */
  std::vector<int> pending_config;
  /*! \brief True if the pending test is part of interaction analysis. */
  bool interaction_phase = false;
  /*! \brief Suspect root id being analyzed if interaction_phase is true. */
  int suspect_root = -1;
  /*! \brief Conclusion if type is Concluded. */
  DebugConclusion conclusion;
};

/*!
 * \brief UI-facing description of the configuration that is currently being tested.
 */
struct DebugPromptInfo
{
  /*! \brief Number of the test, starting at 1. */
  int test_number = 1;
  /*! \brief Number of candidate mods currently enabled. */
  int enabled_mods = 0;
  /*! \brief Number of candidate mods currently disabled. */
  int disabled_mods = 0;
  /*! \brief Total number of candidate mods. */
  int total_candidate_mods = 0;
  /*! \brief True if this test is part of interaction analysis. */
  bool interaction_phase = false;
  /*! \brief Name of the suspect being analyzed if interaction_phase is true. */
  std::string suspect_name = "";
  /*! \brief True if the application has a command that can be launched. */
  bool can_launch = false;
};

/*!
 * \brief UI-facing result of a completed or stopped debugging session.
 */
struct DebugConclusionInfo
{
  /*! \brief True if no suspect could be identified. */
  bool no_solution = false;
  /*! \brief True if there were no enabled mods to test. */
  bool no_candidates = false;
  /*! \brief Number of mods known good. */
  int known_good_mods = 0;
  /*! \brief Number of suspect mods left disabled. */
  int suspect_mods = 0;
  /*! \brief Full plain text report. */
  std::string report = "";
};

/*!
 * \brief UI-facing summary of a persisted debugging session.
 */
struct DebugSessionSummary
{
  /*! \brief Application index. */
  int app_id = -1;
  /*! \brief Application name. */
  std::string app_name = "";
  /*! \brief Command used to launch the application. */
  std::string command = "";
  /*! \brief Profile index the session belongs to. */
  int profile = 0;
  /*! \brief Profile name the session belongs to. */
  std::string profile_name = "";
};

/*!
 * \brief Solver and persisted state for one assisted 50/50 debugging session.
 *
 * The session stores the initial status of every binding of every installed mod, plus the list
 * of tested configurations and their outcomes. The solver is deterministic and re-runs from
 * the stored history, so a session can be serialized after every answer and resumed later.
 */
class DebugSession
{
public:
  /*! \brief Default constructor creates an empty session. */
  DebugSession() = default;
  /*!
   * \brief Creates a session for the given units.
   * \param units All known units and their bindings.
   * \param profile_index Index of the profile the session belongs to.
   * \param profile_name Name of the profile the session belongs to.
   */
  DebugSession(std::vector<DebugUnit> units, int profile_index, std::string profile_name);

  /*! \brief Getter for all units. */
  const std::vector<DebugUnit>& units() const;
  /*! \brief Getter for all recorded tests. */
  const std::vector<DebugTest>& tests() const;
  /*! \brief Getter for the profile index. */
  int profileIndex() const;
  /*! \brief Getter for the profile name. */
  const std::string& profileName() const;
  /*! \brief Returns true if at least one unit is a candidate. */
  bool hasCandidateUnits() const;
  /*! \brief Returns the root ids of all candidate units, sorted. */
  std::vector<int> candidateRoots() const;
  /*! \brief Returns the total number of installed mods in candidate units. */
  int candidateModCount() const;
  /*!
   * \brief Counts installed mods contained in the given enabled units.
   * \param enabled_roots Root ids of enabled units.
   */
  int enabledModCount(const std::vector<int>& enabled_roots) const;
  /*!
   * \brief Returns the unit with the given root id, or nullptr if not found.
   * \param root_mod_id Target root mod id.
   */
  const DebugUnit* findUnit(int root_mod_id) const;
  /*!
   * \brief Records one test result reported by the user.
   * \param enabled Root ids of candidate units that were enabled.
   * \param worked True if the game worked.
   */
  void addTestResult(const std::vector<int>& enabled, bool worked);
  /*! \brief Computes the next test to run or the conclusion of the session. */
  DebugSolveResult solve() const;
  /*!
   * \brief Creates the final plain text report.
   * \param conclusion Conclusion to report.
   * \param app_name Name of the application.
   * \param timestamp Timestamp string included in the report.
   * \return The report text.
   */
  std::string createReport(const DebugConclusion& conclusion,
                           const std::string& app_name,
                           const std::string& timestamp) const;
  /*! \brief Serializes this session to JSON. */
  Json::Value toJson() const;
  /*!
   * \brief Deserializes a session from JSON.
   * \param json Source JSON object.
   * \return The session.
   */
  static DebugSession fromJson(const Json::Value& json);

private:
  /*! \brief Root id of every decision unit. */
  std::vector<DebugUnit> units_;
  /*! \brief Profile index the session belongs to. */
  int profile_index_ = 0;
  /*! \brief Profile name the session belongs to. */
  std::string profile_name_;
  /*! \brief Recorded test results. */
  std::vector<DebugTest> tests_;
};
