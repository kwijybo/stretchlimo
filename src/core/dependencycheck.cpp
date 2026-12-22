#include "dependencycheck.h"
#include "nexus/api.h"
#include <algorithm>
#include <format>
#include <set>
#include <utility>

namespace
{
bool isHttpUrl(const std::string& url)
{
  return url.starts_with("https://") || url.starts_with("http://");
}
}

std::vector<DependencyInfo> findMissingDependencies(
  const nexus::ModRequirements& mod_requirements,
  const std::string& mod_domain_name,
  const std::vector<InstalledRemoteMod>& installed_mods,
  const std::function<std::string(long)>& game_domain_resolver)
{
  std::set<std::pair<std::string, long>> installed;
  for(const auto& mod : installed_mods)
  {
    if(mod.mod_id >= 0 && !mod.domain_name.empty())
      installed.insert({ mod.domain_name, mod.mod_id });
  }

  auto is_installed = [&installed](const std::string& domain_name, long mod_id)
  {
    return installed.contains({ domain_name, mod_id });
  };

  std::vector<DependencyInfo> missing;
  for(const auto& req : mod_requirements.requirements)
  {
    if(req.external_requirement)
    {
      if(!req.url.empty())
      {
        auto domain_and_mod = nexus::Api::extractDomainAndModId(req.url);
        if(domain_and_mod && is_installed(domain_and_mod->first, domain_and_mod->second))
          continue;
      }
      DependencyInfo dependency;
      dependency.name = req.mod_name.empty() ? "Unknown requirement" : req.mod_name;
      dependency.notes = req.notes;
      dependency.mod_id = req.mod_id;
      dependency.external = true;
      if(isHttpUrl(req.url))
        dependency.url = req.url;
      missing.push_back(std::move(dependency));
      continue;
    }

    std::string req_domain = mod_domain_name;
    if(req.game_id >= 0 && mod_requirements.game_id >= 0 &&
       req.game_id != mod_requirements.game_id && game_domain_resolver)
      req_domain = game_domain_resolver(req.game_id);

    if(!req_domain.empty() && req.mod_id >= 0 && is_installed(req_domain, req.mod_id))
      continue;

    DependencyInfo dependency;
    if(req.mod_name.empty())
      dependency.name =
        req.mod_id >= 0 ? std::format("Mod {}", req.mod_id) : "Unknown requirement";
    else
      dependency.name = req.mod_name;
    dependency.notes = req.notes;
    dependency.mod_id = req.mod_id;
    if(!req_domain.empty() && req.mod_id >= 0)
      dependency.url =
        std::format("https://www.nexusmods.com/{}/mods/{}?tab=files", req_domain, req.mod_id);
    else if(isHttpUrl(req.url))
      dependency.url = req.url;
    missing.push_back(std::move(dependency));
  }
  return missing;
}
