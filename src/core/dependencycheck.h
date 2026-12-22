/*!
 * \file dependencycheck.h
 * \brief Header for dependency checking helpers.
 */

#pragma once

#include "nexus/requirement.h"
#include <functional>
#include <string>
#include <vector>


/*!
 * \brief Contains information about a missing dependency of a mod.
 */
struct DependencyInfo
{
  /*! \brief Display name of the missing dependency. */
  std::string name;
  /*! \brief URL to the download page or external site. May be empty. */
  std::string url;
  /*! \brief Free form notes about the dependency. */
  std::string notes;
  /*! \brief NexusMods mod id of the dependency, or -1 if not applicable. */
  long mod_id = -1;
  /*! \brief If true: The dependency is external to NexusMods. */
  bool external = false;
};

/*!
 * \brief Contains the result of a mod dependency check.
 */
struct DependencyCheckResult
{
  /*! \brief Limo mod id of the checked mod. */
  int mod_id = -1;
  /*! \brief Name of the checked mod. */
  std::string mod_name;
  /*! \brief Requirements of the mod that are not satisfied by installed mods. */
  std::vector<DependencyInfo> missing;
};

/*!
 * \brief A mod identified by its NexusMods game domain and mod id.
 */
struct InstalledRemoteMod
{
  /*! \brief NexusMods game domain of the mod. */
  std::string domain_name;
  /*! \brief NexusMods mod id of the mod. */
  long mod_id = -1;
};

/*!
 * \brief Determines which requirements are not satisfied by the given installed mods.
 * \param mod_requirements Requirements of the mod to check.
 * \param mod_domain_name NexusMods game domain of the mod to check.
 * \param installed_mods Installed mods that can satisfy requirements.
 * \param game_domain_resolver Resolves a NexusMods game id to its game domain. May be empty.
 * \return Information about every unsatisfied requirement.
 */
std::vector<DependencyInfo> findMissingDependencies(
  const nexus::ModRequirements& mod_requirements,
  const std::string& mod_domain_name,
  const std::vector<InstalledRemoteMod>& installed_mods,
  const std::function<std::string(long)>& game_domain_resolver);
