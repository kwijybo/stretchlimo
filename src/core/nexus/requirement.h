/*!
 * \file requirement.h
 * \brief Header for the nexus::Requirement struct.
 */

#pragma once

#include <json/json.h>
#include <string>
#include <vector>


/*!
 * \brief The nexus namespace contains structs and functions needed for accessing the NexusMods API.
 */
namespace nexus
{
/*!
 * \brief Contains data for a requirement of a mod on NexusMods.
 */
struct Requirement
{
  /*! \brief NexusMods mod id of the required mod. */
  long mod_id = -1;
  /*! \brief NexusMods game id of the required mod. */
  long game_id = -1;
  /*! \brief Name of the required mod or external requirement. */
  std::string mod_name;
  /*! \brief URL of the required mod or external requirement. */
  std::string url;
  /*! \brief If true: The requirement is external to NexusMods. */
  bool external_requirement = false;
  /*! \brief Free form notes about the requirement. */
  std::string notes;

  /*! \brief Default constructor. */
  Requirement() = default;
  /*!
   * \brief Initializes all members from the given JSON object.
   * \param json_body JSON object generated through an API request.
   */
  explicit Requirement(const Json::Value& json_body);
};

/*!
 * \brief Contains the requirements of a mod on NexusMods.
 */
struct ModRequirements
{
  /*! \brief NexusMods game id of the mod. */
  long game_id = -1;
  /*! \brief Name of the mod on NexusMods. */
  std::string mod_name;
  /*! \brief Requirements declared on the mods NexusMods page. */
  std::vector<Requirement> requirements;
};
}
