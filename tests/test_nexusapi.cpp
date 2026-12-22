#include "../src/core/nexus/api.h"
#include <catch2/catch_test_macros.hpp>
#include <string>


TEST_CASE("NXM URLs are validated", "[nexus]")
{
  const std::string nxm_url =
    "nxm://retrorewindvideostoresimulator/mods/130/files/1014?key=NJoDu8QWYiDW-L_Owei9Yw&expires=1798120541&user_id=2194192&placement=requirements";
  auto match = nexus::Api::nxmUrlIsValid(nxm_url);
  REQUIRE(match);
  REQUIRE((*match)[1].str() == "retrorewindvideostoresimulator");
  REQUIRE((*match)[2].str() == "130");
  REQUIRE((*match)[3].str() == "1014");
  REQUIRE((*match)[4].str() == "NJoDu8QWYiDW-L_Owei9Yw");
  REQUIRE((*match)[5].str() == "1798120541");
  REQUIRE((*match)[6].str() == "2194192");
  REQUIRE(nexus::Api::getNexusPageUrl(nxm_url) ==
          "https://www.nexusmods.com/retrorewindvideostoresimulator/mods/130");

  const std::string nxm_url_without_placement =
    "nxm://retrorewindvideostoresimulator/mods/130/files/1014?key=NJoDu8QWYiDW-L_Owei9Yw&expires=1798120541&user_id=2194192";
  REQUIRE(nexus::Api::nxmUrlIsValid(nxm_url_without_placement));
  REQUIRE_FALSE(nexus::Api::nxmUrlIsValid("nxm://invalid"));
}

TEST_CASE("Download links are parsed", "[nexus]")
{
  const std::string nxm_url =
    "nxm://retrorewindvideostoresimulator/mods/130/files/1014?key=NJoDu8QWYiDW-L_Owei9Yw&expires=1798120541&user_id=2194192&placement=requirements";
  auto nxm_link = nexus::Api::parseDownloadLink(nxm_url);
  REQUIRE(nxm_link);
  REQUIRE(nxm_link->nxm_url == nxm_url);
  REQUIRE(nxm_link->mod_url.empty());
  REQUIRE(nxm_link->file_id == -1);

  const std::string mod_url =
    "https://www.nexusmods.com/retrorewindvideostoresimulator/mods/130?tab=files&file_id=1014&source_placement=requirements";
  auto page_link = nexus::Api::parseDownloadLink(mod_url);
  REQUIRE(page_link);
  REQUIRE(page_link->nxm_url.empty());
  REQUIRE(page_link->mod_url ==
          "https://www.nexusmods.com/retrorewindvideostoresimulator/mods/130");
  REQUIRE(page_link->file_id == 1014);

  REQUIRE_FALSE(nexus::Api::parseDownloadLink(
    "https://www.nexusmods.com/retrorewindvideostoresimulator/mods/130?tab=files"));
  REQUIRE_FALSE(nexus::Api::parseDownloadLink("https://example.com"));
  REQUIRE_FALSE(nexus::Api::parseDownloadLink(""));
}
