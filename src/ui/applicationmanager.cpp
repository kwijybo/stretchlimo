#include "applicationmanager.h"
#include "../core/deployerfactory.h"
#include "../core/installer.h"
#include "../core/pathutils.h"
#include <QCoreApplication>
#include <QDebug>
#include <QMessageBox>
#include <QSettings>
#include <QUrl>
#include <algorithm>
#include <cctype>
#include <charconv>
#include <chrono>
#include <cstdint>
#include <ctime>
#include <regex>
#include <thread>

namespace sfs = std::filesystem;
namespace pu = path_utils;

bool performDownload(ImportModInfo& info, ApplicationManager* app_mgr)
{
  app_mgr->sendLogMessage(Log::LOG_DEBUG,
                          std::format("Downloading from : '{}'", info.remote_download_url));
  std::regex url_regex(R"(.*/(.*)\?.*)");
  std::smatch match;
  if(!std::regex_match(info.remote_download_url, match, url_regex))
    throw std::runtime_error(std::format("Invalid download URL \"{}\"", info.remote_download_url));
  sfs::path download_path = info.target_path;
  if(!sfs::exists(download_path))
    sfs::create_directories(download_path);
  sfs::path file_name = match[1].str();
  const std::string file_name_prefix = file_name.stem();
  const std::string extension = file_name.extension();
  int suffix = 1;
  while(pu::exists(download_path / file_name))
  {
    file_name = file_name_prefix + "(" + std::to_string(suffix) + ")" + extension;
    suffix++;
  }
  std::string file_name_str = file_name.string();
  auto pos = file_name_str.find("%20");
  while(pos != std::string::npos)
  {
    file_name_str.replace(pos, 3, " ");
    pos = file_name_str.find("%20");
  }
  file_name = file_name_str;

  const sfs::path final_path = download_path / file_name;
  const sfs::path part_path = download_path / (file_name.string() + ".part");

  auto parse_int64 = [](std::string_view text, std::int64_t& value) -> bool
  {
    if(text.empty())
      return false;
    const char* begin = text.data();
    const char* end = begin + text.size();
    const auto [ptr, error] = std::from_chars(begin, end, value);
    return error == std::errc() && ptr == end;
  };

  constexpr int max_transient_retries = 3;
  int transient_retries = 0;
  int range_restarts = 0;
  while(true)
  {
    std::uintmax_t resume_offset = 0;
    std::error_code size_error;
    if(sfs::exists(part_path, size_error) && !size_error)
    {
      resume_offset = sfs::file_size(part_path, size_error);
      if(size_error)
        resume_offset = 0;
    }
    if(resume_offset > 0)
    {
      app_mgr->sendLogMessage(
        Log::LOG_INFO,
        std::format("Resuming \"{}\" from byte {}...", file_name.string(), resume_offset));
    }

    std::ofstream fstream;
    bool file_opened = false;
    bool file_error = false;
    bool write_error = false;
    bool restart_required = false;
    bool message_sent = false;
    int current_status = 0;
    std::int64_t progress_offset = static_cast<std::int64_t>(resume_offset);
    std::int64_t content_range_start = -1;
    std::int64_t content_range_total = -1;
    std::chrono::steady_clock::time_point last_progress_emit{};

    cpr::Session session;
    session.SetUrl(cpr::Url(info.remote_download_url));
    if(resume_offset > 0)
      session.SetRange(cpr::Range(static_cast<std::int64_t>(resume_offset)));
    session.SetHeaderCallback(cpr::HeaderCallback(
      [&](std::string_view header, intptr_t) -> bool
      {
        while(!header.empty() && (header.back() == '\r' || header.back() == '\n'))
          header.remove_suffix(1);
        if(header.starts_with("HTTP/"))
        {
          current_status = 0;
          content_range_start = -1;
          content_range_total = -1;
          const auto space = header.find(' ');
          if(space != std::string_view::npos)
          {
            auto code = header.substr(space + 1);
            while(!code.empty() &&
                  !std::isdigit(static_cast<unsigned char>(code.front())))
              code.remove_prefix(1);
            const auto digits_end = code.find_first_not_of("0123456789");
            std::int64_t status = 0;
            if(parse_int64(code.substr(0, digits_end), status))
              current_status = static_cast<int>(status);
          }
          return true;
        }
        if(header.empty())
        {
          if(current_status == 200)
          {
            progress_offset = 0;
            if(resume_offset > 0)
            {
              restart_required = true;
              return false;
            }
            fstream.open(part_path, std::ios::binary | std::ios::trunc);
            if(!fstream.is_open())
            {
              file_error = true;
              return false;
            }
            file_opened = true;
          }
          else if(current_status == 206)
          {
            if(content_range_start != static_cast<std::int64_t>(resume_offset))
            {
              restart_required = true;
              return false;
            }
            progress_offset = content_range_start;
            const auto mode =
              std::ios::binary | (resume_offset > 0 ? std::ios::app : std::ios::trunc);
            fstream.open(part_path, mode);
            if(!fstream.is_open())
            {
              file_error = true;
              return false;
            }
            file_opened = true;
          }
          return true;
        }
        const auto colon = header.find(':');
        if(colon == std::string_view::npos)
          return true;
        std::string key(header.substr(0, colon));
        std::transform(key.begin(),
                       key.end(),
                       key.begin(),
                       [](unsigned char c) { return std::tolower(c); });
        if(key != "content-range")
          return true;
        std::string value(header.substr(colon + 1));
        const auto first = value.find_first_not_of(" \t");
        if(first == std::string::npos)
          return true;
        const auto last = value.find_last_not_of(" \t");
        value = value.substr(first, last - first + 1);
        const std::string prefix = "bytes ";
        if(!value.starts_with(prefix))
          return true;
        const std::string_view range(value.data() + prefix.size(), value.size() - prefix.size());
        if(range.starts_with("*/"))
        {
          std::int64_t total = -1;
          if(parse_int64(range.substr(2), total))
            content_range_total = total;
          return true;
        }
        const auto dash = range.find('-');
        const auto slash = range.find('/');
        if(dash == std::string_view::npos || slash == std::string_view::npos || dash > slash)
          return true;
        std::int64_t start = -1;
        std::int64_t total = -1;
        if(parse_int64(range.substr(0, dash), start))
          content_range_start = start;
        if(parse_int64(range.substr(slash + 1), total))
          content_range_total = total;
        return true;
      }));
    session.SetProgressCallback(cpr::ProgressCallback(
      [app_mgr, &message_sent, &file_name, &last_progress_emit, &progress_offset](
        auto download_total,
        auto download_now,
        auto upload_total,
        auto upload_now,
        intptr_t user_data)
      {
        const auto offset = static_cast<cpr::cpr_pf_arg_t>(progress_offset);
        const auto known_total = download_total > 0 ? download_total + offset : 0;
        const auto current_bytes = download_now + offset;
        if(!message_sent && known_total > 0)
        {
          std::string size_string;
          long last_size = 0;
          long size = static_cast<long>(known_total);
          int exp = 0;
          const std::vector<std::string> units{ "B", "KiB", "MiB", "GiB", "TiB", "PiB", "EiB" };
          while(size > 1024 && exp < units.size())
          {
            last_size = size;
            size /= 1024;
            exp++;
          }
          last_size /= 1.024;
          size_string = std::to_string(size);
          const int first_digit = (last_size / 100) % 10;
          const int second_digit = (last_size / 10) % 10;
          if(first_digit != 0 || second_digit != 0)
            size_string += "." + std::to_string(first_digit);
          if(second_digit != 0)
            size_string += std::to_string(second_digit);
          size_string += units[exp];

          app_mgr->sendLogMessage(
            Log::LOG_INFO,
            ("Downloading \"" + file_name.string() + "\" with size: ").c_str() + size_string +
              "...");
          message_sent = true;
        }
        const auto now = std::chrono::steady_clock::now();
        const bool total_known = download_total > 0;
        const bool finished = total_known && download_now >= download_total;
        if(last_progress_emit == std::chrono::steady_clock::time_point{} ||
           now - last_progress_emit >= std::chrono::milliseconds(200) || finished)
        {
          app_mgr->sendDownloadProgress(static_cast<qint64>(current_bytes),
                                        known_total > 0 ? static_cast<qint64>(known_total) : 0);
          last_progress_emit = now;
        }
        return true;
      }));
    cpr::Response response = session.Download(
      cpr::WriteCallback(
        [&fstream, &file_opened, &write_error](std::string_view data, intptr_t) -> bool
        {
          if(!file_opened)
            return true;
          fstream.write(data.data(), static_cast<std::streamsize>(data.size()));
          if(!fstream)
          {
            write_error = true;
            return false;
          }
          return true;
        }));

    if(restart_required)
    {
      if(fstream.is_open())
        fstream.close();
      std::error_code remove_error;
      sfs::remove(part_path, remove_error);
      if(range_restarts == 0)
      {
        range_restarts++;
        app_mgr->sendLogMessage(
          Log::LOG_WARNING,
          std::format("Server did not accept resume request for \"{}\", restarting download.",
                      file_name.string()));
        continue;
      }
      throw std::runtime_error("Download failed: Unexpected range response from server.");
    }
    if(fstream.is_open())
      fstream.close();
    if(file_error || write_error)
      throw std::runtime_error("Failed to write to disk.");
    if(response.error.code != cpr::ErrorCode::OK)
    {
      std::string error_message = response.error.message;
      if(error_message.empty())
        error_message = std::to_string(response.error.code);
      const auto error_code = response.error.code;
      const bool retryable = error_code == cpr::ErrorCode::PARTIAL_FILE ||
                             error_code == cpr::ErrorCode::COULDNT_CONNECT ||
                             error_code == cpr::ErrorCode::COULDNT_RESOLVE_HOST ||
                             error_code == cpr::ErrorCode::OPERATION_TIMEDOUT ||
                             error_code == cpr::ErrorCode::RECV_ERROR ||
                             error_code == cpr::ErrorCode::SEND_ERROR ||
                             error_code == cpr::ErrorCode::GOT_NOTHING ||
                             error_code == cpr::ErrorCode::HTTP2 ||
                             error_code == cpr::ErrorCode::HTTP2_STREAM ||
                             error_code == cpr::ErrorCode::SSL_CONNECT_ERROR;
      if(retryable && transient_retries < max_transient_retries)
      {
        transient_retries++;
        app_mgr->sendLogMessage(
          Log::LOG_WARNING,
          std::format("Download of \"{}\" interrupted: {}. Retrying ({}/{}).",
                      file_name.string(),
                      error_message,
                      transient_retries,
                      max_transient_retries));
        std::this_thread::sleep_for(std::chrono::seconds(1));
        continue;
      }
      throw std::runtime_error("Download failed: \"" + error_message + "\" (code " +
                               std::to_string(response.status_code) + ").");
    }
    if(response.status_code == 416 && resume_offset > 0)
    {
      if(content_range_total >= 0 &&
         static_cast<std::uintmax_t>(content_range_total) == resume_offset)
        break;
      std::error_code remove_error;
      sfs::remove(part_path, remove_error);
      if(range_restarts == 0)
      {
        range_restarts++;
        app_mgr->sendLogMessage(
          Log::LOG_WARNING,
          std::format("Partial download of \"{}\" is invalid, restarting download.",
                      file_name.string()));
        continue;
      }
      throw std::runtime_error("Download failed with response: \"" + response.status_line +
                               "\" (code " + std::to_string(response.status_code) + ").");
    }
    if(response.status_code != 200 && response.status_code != 206)
    {
      throw std::runtime_error("Download failed with response: \"" + response.status_line +
                               "\" (code " + std::to_string(response.status_code) + ").");
    }
    break;
  }

  std::error_code rename_error;
  sfs::remove(final_path, rename_error);
  sfs::rename(part_path, final_path);
  info.local_source = final_path;
  info.current_path = info.local_source;
  return true;
}

bool performExtraction(ImportModInfo& info, ApplicationManager* app_mgr)
{
  info.last_action_was_successful = false;
  auto progress_callback = [app_mgr](float progress) { app_mgr->sendUpdateProgress(progress); };
  ProgressNode node(progress_callback);
  Installer::extract(info.local_source, info.target_path, &node);
  info.current_path = info.target_path;
  info.last_action_was_successful = true;
  return true;
}

ApplicationManager::ApplicationManager(QObject* parent) : QObject{ parent }
{
  if(number_of_instances_ > 0)
    throw std::runtime_error("Do not instantiate more than one ApplicationManager!");
  number_of_instances_++;
  Installer::log = [app_mgr = this](Log::LogLevel log_level, const std::string& message)
  { app_mgr->sendLogMessage(log_level, message); };
}

ApplicationManager::~ApplicationManager()
{
  number_of_instances_--;
}

void ApplicationManager::init()
{
  updateState();
}

void ApplicationManager::sendLogMessage(Log::LogLevel log_level, const std::string& message)
{
  emit logMessage(log_level, message.c_str());
}

std::string ApplicationManager::toString() const
{
  std::string summary = "";
  for(int i = 0; const auto& app : apps_)
  {
    summary += "[" + std::to_string(i) + "] " + app.name() + "\n";
    for(int j = 0; const auto& profile : app.getProfileNames())
    {
      summary += "\t[" + std::to_string(j) + "] " + profile + "\n";
      j++;
    }
    i++;
  }
  return summary;
}

int ApplicationManager::getNumApplications() const
{
  return apps_.size();
}

int ApplicationManager::getNumProfiles(int app_id) const
{
  if(app_id >= 0 && app_id < apps_.size())
    return apps_[app_id].getProfileNames().size();
  return 0;
}

void ApplicationManager::enableExceptions(bool enabled)
{
  throw_exceptions_ = enabled;
}

void ApplicationManager::updateSettings()
{
  QSettings settings(QCoreApplication::applicationName());
  settings.beginWriteArray("staging_directories");
  for(int i = 0; i < apps_.size(); i++)
  {
    settings.setArrayIndex(i);
    settings.setValue(QString::number(i), apps_[i].getStagingDir().c_str());
  }
  settings.endArray();
}

void ApplicationManager::updateState()
{
  apps_.clear();
  QSettings settings(QCoreApplication::applicationName());
  int num_apps = settings.beginReadArray("staging_directories");
  for(int i = 0; i < num_apps; i++)
  {
    sfs::path staging_dir;
    settings.setArrayIndex(i);
    if(settings.contains(QString::number(i)))
      staging_dir = settings.value(QString::number(i)).toString().toStdString();
    else
    {
      handleParseError(settings.fileName().toStdString(), "Could not parse staging directories.");
      continue;
    }
    int code = ModdedApplication::verifyStagingDir(staging_dir);
    if(code != 0)
    {
      handleAddAppError(code, staging_dir);
      continue;
    }
    try
    {
      apps_.emplace_back(staging_dir);
      apps_.back().setProgressCallback([app_mgr = this](float p)
                                       { app_mgr->sendUpdateProgress(p); });
      apps_.back().setLog([app_mgr = this](Log::LogLevel log_level, const std::string& message)
                          { app_mgr->sendLogMessage(log_level, message); });
    }
    catch(Json::RuntimeError& error)
    {
      handleParseError((staging_dir / ModdedApplication::CONFIG_FILE_NAME).string(), error.what());
      continue;
    }
    catch(Json::LogicError& error)
    {
      handleParseError((staging_dir / ModdedApplication::CONFIG_FILE_NAME).string(), error.what());
      continue;
    }
    catch(ParseError& error)
    {
      handleParseError((staging_dir / ModdedApplication::CONFIG_FILE_NAME).string(), error.what());
      continue;
    }
    catch(sfs::filesystem_error& error)
    {
      handleParseError((staging_dir / ModdedApplication::CONFIG_FILE_NAME).string(), error.what());
      continue;
    }
    catch(std::runtime_error& error)
    {
      handleParseError((staging_dir / ModdedApplication::CONFIG_FILE_NAME).string(), error.what());
      continue;
    }
    catch(std::invalid_argument& error)
    {
      handleParseError((staging_dir / ModdedApplication::CONFIG_FILE_NAME).string(), error.what());
      continue;
    }
    catch(std::logic_error& error)
    {
      handleParseError((staging_dir / ModdedApplication::CONFIG_FILE_NAME).string(), error.what());
      continue;
    }
    catch(...)
    {
      handleParseError((staging_dir / ModdedApplication::CONFIG_FILE_NAME).string(),
                       "Unexpected error!");
      continue;
    }
  }
  settings.endArray();
}

bool ApplicationManager::appIndexIsValid(int app_id, bool show_error)
{
  if(app_id >= 0 && app_id < apps_.size())
    return true;
  if(show_error)
    emit sendError("Error", "App index \"" + QString::number(app_id) + "\" out of range!");
  return false;
}

bool ApplicationManager::deployerIndexIsValid(int app_id, int deployer, bool show_error)
{
  if(deployer >= 0 && deployer < apps_[app_id].getNumDeployers())
    return true;
  if(show_error)
    emit sendError("Error", "Deployer index \"" + QString::number(deployer) + "\" out of range!");
  return false;
}

void ApplicationManager::handleAddAppError(int code, sfs::path staging_dir)
{
  if(code == 1)
    emit sendError(
      "Error", "Could not read from config file in " + QString(staging_dir.string().c_str()) + "!");
  else
    emit sendError("Error",
                   "Could not parse config file in " + QString(staging_dir.string().c_str()) + "!");
  emit completedOperations();
}

void ApplicationManager::handleAddDeployerError(int code,
                                                sfs::path staging_dir,
                                                sfs::path dest_dir,
                                                const std::string& error_message)
{
  if(code == 1)
    emit sendError("Error",
                   "Could not write to staging dir " + QString(staging_dir.string().c_str()) + "!");
  else if(code == 2)
    emit sendError(
      "Error",
      "Could not create hard link from\n\"" + QString(staging_dir.string().c_str()) + "\"\nto\n\"" +
        QString(dest_dir.string().c_str()) + "\".\n" +
        "Ensure that both directories are on the same partition!\n" "Alternatively: " "Switch to " "sym " "link deployment.");
  else if(code == 3)
    emit sendError("Error",
                   "Could no copy files\n\"" + QString(staging_dir.string().c_str()) +
                     "\"\nto\n\"" + QString(dest_dir.string().c_str()) + "\"!");
  if(code != 0)
    emit logMessage(Log::LOG_ERROR, error_message.c_str());
}

void ApplicationManager::handleParseError(std::string path, std::string message)
{
  emit sendError("Error",
                 ("Error parsing settings file in \"" + path + "\".\n" + message +
                  "\n\n A backup of the last known good state, named \"." +
                  ModdedApplication::CONFIG_FILE_NAME + ".bak\", exists in the same directory.")
                   .c_str());
  emit completedOperations();
}

void ApplicationManager::sendUpdateProgress(float progress)
{
  emit updateProgress(progress);
}

void ApplicationManager::sendDownloadProgress(qint64 downloaded, qint64 total)
{
  emit downloadProgress(downloaded, total);
}

void ApplicationManager::sendLogMessage(Log::LogLevel level, QString message)
{
  emit logMessage(level, message);
}

void ApplicationManager::addApplication(EditApplicationInfo info)
{
  sfs::path staging_dir{ info.staging_dir };
  int code = ModdedApplication::verifyStagingDir(staging_dir);
  if(code == 0)
  {
    try
    {
      apps_.emplace_back(staging_dir, info.name, info.command, info.icon_path, info.app_version);
      apps_.back().setProgressCallback([app_mgr = this](float p)
                                       { app_mgr->sendUpdateProgress(p); });
      apps_.back().setLog([app_mgr = this](Log::LogLevel log_level, const std::string& message)
                          { app_mgr->sendLogMessage(log_level, message); });

      for(const auto& depl_info : info.deployers)
        apps_.back().addDeployer(depl_info);
      apps_.back().fixInvalidHardLinkDeployers();
      for(const auto& tag : info.auto_tags)
        apps_.back().addAutoTag(tag, true);
      updateSettings();
      emit completedOperations("Application added");
    }
    catch(Json::RuntimeError& error)
    {
      handleParseError(staging_dir / ModdedApplication::CONFIG_FILE_NAME, error.what());
    }
    catch(Json::LogicError& error)
    {
      handleParseError(staging_dir / ModdedApplication::CONFIG_FILE_NAME, error.what());
    }
    catch(ParseError& error)
    {
      handleParseError(staging_dir / ModdedApplication::CONFIG_FILE_NAME, error.what());
    }
    catch(sfs::filesystem_error& error)
    {
      handleParseError((staging_dir / ModdedApplication::CONFIG_FILE_NAME).string(), error.what());
    }
    catch(std::runtime_error& error)
    {
      handleParseError((staging_dir / ModdedApplication::CONFIG_FILE_NAME).string(), error.what());
    }
    catch(std::invalid_argument& error)
    {
      handleParseError((staging_dir / ModdedApplication::CONFIG_FILE_NAME).string(), error.what());
    }
    catch(std::logic_error& error)
    {
      handleParseError((staging_dir / ModdedApplication::CONFIG_FILE_NAME).string(), error.what());
    }
    catch(...)
    {
      handleParseError((staging_dir / ModdedApplication::CONFIG_FILE_NAME).string(),
                       "Unexpected error while adding application!");
    }
  }
  else
    handleAddAppError(code, staging_dir);
}

void ApplicationManager::removeApplication(int app_id, bool cleanup)
{
  if(!appIndexIsValid(app_id))
    return;
  if(cleanup)
    handleExceptions<&ModdedApplication::deleteAllData>(app_id);
  apps_.erase(apps_.begin() + app_id);
  updateSettings();
}

void ApplicationManager::deployMods(int app_id)
{
  if(appIndexIsValid(app_id))
  {
    auto ret_val = handleExceptions(&ModdedApplication::verifyDeployerDirectories, apps_[app_id]);
    if(ret_val)
    {
      auto [code, path, message] = *ret_val;
      handleAddDeployerError(code, apps_[app_id].getStagingDir(), path, message);
      if(code == 0)
        handleExceptions<&ModdedApplication::deployMods>(app_id);
    }
  }
  emit completedOperations("Mods deployed");
}

void ApplicationManager::deployModsFor(int app_id, std::vector<int> deployer_ids)
{
  if(appIndexIsValid(app_id))
  {
    for(int deployer : deployer_ids)
    {
      if(!deployerIndexIsValid(app_id, deployer))
      {
        emit completedOperations();
        return;
      }
    }
    auto ret_val = handleExceptions(&ModdedApplication::verifyDeployerDirectories, apps_[app_id]);
    if(ret_val)
    {
      auto [code, path, message] = *ret_val;
      handleAddDeployerError(code, apps_[app_id].getStagingDir(), path, message);
      if(code == 0)
        handleExceptions<&ModdedApplication::deployModsFor>(app_id, deployer_ids);
    }
  }
  emit completedOperations("Mods deployed");
}

void ApplicationManager::unDeployMods(int app_id)
{
  if(appIndexIsValid(app_id))
    handleExceptions<&ModdedApplication::unDeployMods>(app_id);
  emit completedOperations("Mods undeployed");
}

void ApplicationManager::unDeployModsFor(int app_id, std::vector<int> deployer_ids)
{
  if(appIndexIsValid(app_id))
    handleExceptions<&ModdedApplication::unDeployModsFor>(app_id, deployer_ids);
  emit completedOperations("Mods undeployed");
}

void ApplicationManager::installMod(int app_id, ImportModInfo info)
{
  bool has_thrown = false;
  int mod_id = -1;
  if(appIndexIsValid(app_id))
  {
    has_thrown = handleExceptions<&ModdedApplication::installMod>(app_id, info);
    if(has_thrown)
      handleExceptions<&ModdedApplication::cleanupFailedInstallation>(app_id);
    else
      mod_id = apps_[app_id].getLastInstalledModId();
  }
  emit modInstallationComplete(!has_thrown, app_id, mod_id);
}

void ApplicationManager::uninstallMods(int app_id,
                                       std::vector<int> mod_ids,
                                       std::string installer_type)
{
  if(appIndexIsValid(app_id))
    handleExceptions<&ModdedApplication::uninstallMods>(app_id, mod_ids, installer_type);
  emit completedOperations(std::format("Mod{} removed", mod_ids.size() == 1 ? "" : "s").c_str());
}

void ApplicationManager::changeLoadorder(int app_id, int deployer, int from_idx, int to_idx)
{
  if(appIndexIsValid(app_id) && deployerIndexIsValid(app_id, deployer))
    handleExceptions<&ModdedApplication::changeLoadorder>(app_id, deployer, from_idx, to_idx);
}

void ApplicationManager::updateModDeployers(int app_id,
                                            std::vector<int> mod_ids,
                                            std::vector<bool> deployers)
{
  if(appIndexIsValid(app_id))
    handleExceptions<&ModdedApplication::updateModDeployers>(app_id, mod_ids, deployers);
  emit completedOperations("Deployers updated");
}

void ApplicationManager::removeModFromDeployer(int app_id, int deployer, int mod_id)
{
  if(appIndexIsValid(app_id) && deployerIndexIsValid(app_id, deployer))
    handleExceptions<&ModdedApplication::removeModFromDeployer>(
      app_id, deployer, mod_id, true, std::optional<ProgressNode*>{});
  emit completedOperations("Deployers updated");
}

void ApplicationManager::setModStatus(int app_id, int deployer, int mod_id, bool status)
{
  if(appIndexIsValid(app_id) && deployerIndexIsValid(app_id, deployer))
    handleExceptions<&ModdedApplication::setModStatus>(app_id, deployer, mod_id, status);
}

void ApplicationManager::addDeployer(int app_id, EditDeployerInfo info)
{
  if(appIndexIsValid(app_id))
    handleExceptions<&ModdedApplication::addDeployer>(app_id, info);
  emit completedOperations("Deployer added");
}

void ApplicationManager::removeDeployer(int app_id, int deployer, bool cleanup)
{
  if(appIndexIsValid(app_id) && deployerIndexIsValid(app_id, deployer))
    handleExceptions<&ModdedApplication::removeDeployer>(app_id, deployer, cleanup);
}

void ApplicationManager::getDeployerNames(int app_id, bool is_new)
{
  QStringList names{};
  if(appIndexIsValid(app_id, false))
  {
    for(const auto& name : apps_[app_id].getDeployerNames())
      names << name.c_str();
  }
  emit sendDeployerNames(names, is_new);
}

void ApplicationManager::getModInfo(int app_id)
{
  if(appIndexIsValid(app_id, false))
  {
    auto info = handleExceptions(&ModdedApplication::getModInfo, apps_[app_id]);
    if(info)
    {
      emit sendModInfo(*info);
      return;
    }
  }
  emit sendModInfo(std::vector<ModInfo>{});
}

void ApplicationManager::getDeployerInfo(int app_id, int deployer)
{
  if(appIndexIsValid(app_id, false) && deployerIndexIsValid(app_id, deployer, false))
  {
    auto info = handleExceptions(&ModdedApplication::getDeployerInfo, apps_[app_id], deployer);
    if(info)
    {
      emit sendDeployerInfo(*info);
      return;
    }
  }
  emit sendDeployerInfo(DeployerInfo{});
}

void ApplicationManager::getApplicationNames(bool is_new)
{
  QStringList names{};
  QStringList icon_paths{};
  for(const auto& app : apps_)
  {
    names.append(app.name().c_str());
    icon_paths.append(app.iconPath().string().c_str());
  }
  emit sendApplicationNames(names, icon_paths, is_new);
}

void ApplicationManager::changeModName(int app_id, int mod_id, QString new_name)
{
  if(appIndexIsValid(app_id))
    handleExceptions<&ModdedApplication::changeModName>(app_id, mod_id, new_name.toStdString());
}

void ApplicationManager::getFileConflicts(int app_id, int deployer, int mod_id, bool show_disabled)
{
  if(appIndexIsValid(app_id) && deployerIndexIsValid(app_id, deployer))
  {
    auto conflicts = handleExceptions(
      &ModdedApplication::getFileConflicts, apps_[app_id], deployer, mod_id, show_disabled);
    if(conflicts)
      emit sendFileConflicts(*conflicts);
  }
  emit completedOperations();
}

void ApplicationManager::getAppInfo(int app_id)
{
  if(!appIndexIsValid(app_id, false))
  {
    emit sendAppInfo(AppInfo{});
    return;
  }
  emit sendAppInfo(apps_[app_id].getAppInfo());
}

void ApplicationManager::addTool(int app_id, Tool tool)
{
  if(appIndexIsValid(app_id))
    handleExceptions<&ModdedApplication::addTool>(app_id, tool);
}

void ApplicationManager::removeTool(int app_id, int tool_id)
{
  if(appIndexIsValid(app_id))
    handleExceptions<&ModdedApplication::removeTool>(app_id, tool_id);
}

void ApplicationManager::editApplication(EditApplicationInfo info, int app_id)
{
  if(appIndexIsValid(app_id))
  {
    if(!handleExceptions<&ModdedApplication::setStagingDir>(
         app_id, info.staging_dir, info.move_staging_dir))
    {
      handleExceptions<&ModdedApplication::setName>(app_id, info.name);
      handleExceptions<&ModdedApplication::setCommand>(app_id, info.command);
      handleExceptions<&ModdedApplication::setIconPath>(app_id, info.icon_path);
      handleExceptions<&ModdedApplication::setAppVersion>(app_id, info.app_version);
    }
    updateSettings();
  }
}

void ApplicationManager::editDeployer(EditDeployerInfo info, int app_id, int deployer)
{
  if(appIndexIsValid(app_id) && deployerIndexIsValid(app_id, deployer))
    handleExceptions<&ModdedApplication::editDeployer>(app_id, deployer, info);
}

void ApplicationManager::getModConflicts(int app_id, int deployer, int mod_id)
{
  if(appIndexIsValid(app_id) && deployerIndexIsValid(app_id, deployer))
  {
    auto conflicts =
      handleExceptions(&ModdedApplication::getModConflicts, apps_[app_id], deployer, mod_id);
    if(conflicts)
      emit sendModConflicts(*conflicts);
  }
  emit completedOperations();
}

void ApplicationManager::setProfile(int app_id, int profile)
{
  if(appIndexIsValid(app_id, false))
    handleExceptions<&ModdedApplication::setProfile>(app_id, profile);
}

void ApplicationManager::addProfile(int app_id, EditProfileInfo info)
{
  if(appIndexIsValid(app_id))
    handleExceptions<&ModdedApplication::addProfile>(app_id, info);
}

void ApplicationManager::removeProfile(int app_id, int profile)
{
  if(appIndexIsValid(app_id))
    handleExceptions<&ModdedApplication::removeProfile>(app_id, profile);
}

void ApplicationManager::getProfileNames(int app_id, bool is_new)
{
  QStringList names{};
  if(appIndexIsValid(app_id, false))
  {
    for(const auto& name : apps_[app_id].getProfileNames())
      names << name.c_str();
  }
  emit sendProfileNames(names, is_new);
}

void ApplicationManager::editProfile(int app_id, int profile, EditProfileInfo info)
{
  if(appIndexIsValid(app_id))
    handleExceptions<&ModdedApplication::editProfile>(app_id, profile, info);
}

void ApplicationManager::editTool(int app_id, int tool_id, Tool new_tool)
{
  if(appIndexIsValid(app_id))
    handleExceptions<&ModdedApplication::editTool>(app_id, tool_id, new_tool);
}

void ApplicationManager::addModToGroup(int app_id, int mod_id, int group)
{
  if(appIndexIsValid(app_id))
    handleExceptions<&ModdedApplication::addModToGroup>(
      app_id, mod_id, group, std::optional<ProgressNode*>{});
  emit completedOperations("Mod added to group");
}

void ApplicationManager::removeModFromGroup(int app_id, int mod_id)
{
  if(appIndexIsValid(app_id))
    handleExceptions<&ModdedApplication::removeModFromGroup>(
      app_id, mod_id, true, std::optional<ProgressNode*>{});
  emit completedOperations("Mod removed from group");
}

void ApplicationManager::createGroup(int app_id, int first_mod_id, int second_mod_id)
{
  if(appIndexIsValid(app_id))
    handleExceptions<&ModdedApplication::createGroup>(
      app_id, first_mod_id, second_mod_id, std::optional<ProgressNode*>{});
  emit completedOperations("Mod added to group");
}

void ApplicationManager::changeActiveGroupMember(int app_id, int group, int mod_id)
{
  if(appIndexIsValid(app_id))
    handleExceptions<&ModdedApplication::changeActiveGroupMember>(
      app_id, group, mod_id, std::optional<ProgressNode*>{});
  emit completedOperations();
}

void ApplicationManager::changeModVersion(int app_id, int mod_id, QString new_version)
{
  if(appIndexIsValid(app_id))
    handleExceptions<&ModdedApplication::changeModVersion>(
      app_id, mod_id, new_version.toStdString());
}

void ApplicationManager::sortModsByConflicts(int app_id, int deployer)
{
  if(appIndexIsValid(app_id) && deployerIndexIsValid(app_id, deployer))
    handleExceptions<&ModdedApplication::sortModsByConflicts>(app_id, deployer);
  emit completedOperations("Mods sorted");
}

void ApplicationManager::extractArchive(ImportModInfo info)
{
  handleExceptionsForFunction(performExtraction, info, this);
  emit extractionComplete(info);
}

void ApplicationManager::addBackupTarget(int app_id,
                                         QString path,
                                         QString name,
                                         QString default_backup,
                                         QString first_backup)
{
  if(appIndexIsValid(app_id))
  {
    std::vector<std::string> backup_names{ default_backup.toStdString() };
    if(!first_backup.isEmpty())
      backup_names.push_back(first_backup.toStdString());
    handleExceptions<&ModdedApplication::addBackupTarget>(
      app_id, path.toStdString(), name.toStdString(), backup_names);
  }
  emit completedOperations("Backup target added");
}

void ApplicationManager::removeBackupTarget(int app_id, int target_id)
{
  if(appIndexIsValid(app_id))
    handleExceptions<&ModdedApplication::removeBackupTarget>(app_id, target_id);
  emit completedOperations("Backup target removed");
}

void ApplicationManager::addBackup(int app_id, int target_id, QString name, int source)
{
  if(appIndexIsValid(app_id))
    handleExceptions<&ModdedApplication::addBackup>(app_id, target_id, name.toStdString(), source);
  emit completedOperations("Backup added");
}

void ApplicationManager::removeBackup(int app_id, int target_id, int backup_id)
{
  if(appIndexIsValid(app_id))
    handleExceptions<&ModdedApplication::removeBackup>(app_id, target_id, backup_id);
  emit completedOperations("Backup removed");
}

void ApplicationManager::setActiveBackup(int app_id, int target_id, int backup_id)
{
  if(appIndexIsValid(app_id))
    handleExceptions<&ModdedApplication::setActiveBackup>(app_id, target_id, backup_id);
  emit completedOperations();
}

void ApplicationManager::getBackupTargets(int app_id)
{
  if(appIndexIsValid(app_id))
    emit sendBackupTargets(apps_[app_id].getBackupTargets());
}

void ApplicationManager::setBackupName(int app_id, int target_id, int backup_id, QString name)
{
  if(appIndexIsValid(app_id))
    handleExceptions<&ModdedApplication::setBackupName>(
      app_id, target_id, backup_id, name.toStdString());
}

void ApplicationManager::setBackupTargetName(int app_id, int target_id, QString name)
{
  if(appIndexIsValid(app_id))
    handleExceptions<&ModdedApplication::setBackupTargetName>(
      app_id, target_id, name.toStdString());
}

void ApplicationManager::overwriteBackup(int app_id,
                                         int target_id,
                                         int source_backup,
                                         int dest_backup)
{
  if(appIndexIsValid(app_id))
    handleExceptions<&ModdedApplication::overwriteBackup>(
      app_id, target_id, source_backup, dest_backup);
  emit completedOperations("Backup overwritten");
}

void ApplicationManager::onScrollLists()
{
  emit scrollLists();
}

void ApplicationManager::uninstallGroupMembers(int app_id, const std::vector<int>& mod_ids)
{
  if(appIndexIsValid(app_id))
    handleExceptions<&ModdedApplication::uninstallGroupMembers>(app_id, mod_ids);
  emit completedOperations("Group members removed");
}

void ApplicationManager::addManualTag(int app_id, QString tag_name)
{
  if(appIndexIsValid(app_id))
    handleExceptions<&ModdedApplication::addManualTag>(app_id, tag_name.toStdString());
}

void ApplicationManager::removeManualTag(int app_id, QString tag_name)
{
  if(appIndexIsValid(app_id))
    handleExceptions<&ModdedApplication::removeManualTag>(app_id, tag_name.toStdString(), true);
}

void ApplicationManager::changeManualTagName(int app_id, QString old_name, QString new_name)
{
  if(appIndexIsValid(app_id))
    handleExceptions<&ModdedApplication::changeManualTagName>(
      app_id, old_name.toStdString(), new_name.toStdString(), true);
}

void ApplicationManager::addTagsToMods(int app_id,
                                       QStringList tag_names,
                                       const std::vector<int>& mod_ids)
{
  if(!appIndexIsValid(app_id))
    return;

  std::vector<std::string> tag_vector;
  for(const auto& tag_name : tag_names)
    tag_vector.push_back(tag_name.toStdString());
  handleExceptions<&ModdedApplication::addTagsToMods>(app_id, tag_vector, mod_ids);
}

void ApplicationManager::removeTagsFromMods(int app_id,
                                            QStringList tag_names,
                                            const std::vector<int>& mod_ids)
{
  if(!appIndexIsValid(app_id))
    return;

  std::vector<std::string> tag_vector;
  for(const auto& tag_name : tag_names)
    tag_vector.push_back(tag_name.toStdString());
  handleExceptions<&ModdedApplication::removeTagsFromMods>(app_id, tag_vector, mod_ids);
}

void ApplicationManager::setTagsForMods(int app_id,
                                        QStringList tag_names,
                                        const std::vector<int>& mod_ids)
{
  if(appIndexIsValid(app_id))
  {
    std::vector<std::string> string_vec;
    for(const auto& name : tag_names)
      string_vec.push_back(name.toStdString());
    handleExceptions<&ModdedApplication::setTagsForMods>(app_id, string_vec, mod_ids);
  }
}

void ApplicationManager::editManualTags(int app_id, std::vector<EditManualTagAction> actions)
{
  if(appIndexIsValid(app_id))
    handleExceptions<&ModdedApplication::editManualTags>(app_id, actions);
}

void ApplicationManager::editAutoTags(int app_id, std::vector<EditAutoTagAction> actions)
{
  if(appIndexIsValid(app_id))
    handleExceptions<&ModdedApplication::editAutoTags>(app_id, actions);
  emit completedOperations("Auto tags updated");
}

void ApplicationManager::reapplyAutoTags(int app_id)
{
  if(appIndexIsValid(app_id))
    handleExceptions<&ModdedApplication::reapplyAutoTags>(app_id);
  emit completedOperations("Auto tags updated");
}

void ApplicationManager::updateAutoTags(int app_id, std::vector<int> mod_ids)
{
  if(appIndexIsValid(app_id))
    handleExceptions<&ModdedApplication::updateAutoTags>(app_id, mod_ids);
  emit completedOperations("Auto tags updated");
}

void ApplicationManager::editModSources(int app_id,
                                        int mod_id,
                                        QString local_source,
                                        QString remote_source)
{
  if(appIndexIsValid(app_id))
    handleExceptions<&ModdedApplication::setModSources>(
      app_id, mod_id, local_source.toStdString(), remote_source.toStdString());
}

void ApplicationManager::getNexusPage(int app_id, int mod_id)
{
  if(appIndexIsValid(app_id))
  {
    auto page = handleExceptions(&ModdedApplication::getNexusPage, apps_[app_id], mod_id);
    if(page)
      emit sendNexusPage(app_id, mod_id, *page);
  }
  emit completedOperations();
}

void ApplicationManager::checkModDependencies(int app_id, int mod_id, bool manual)
{
  if(appIndexIsValid(app_id))
  {
    auto result = handleExceptions(
      &ModdedApplication::checkModDependencies, apps_[app_id], mod_id);
    if(result)
      emit sendModDependencies(app_id, *result, manual);
  }
  if(manual)
    emit completedOperations();
}

void ApplicationManager::downloadMod(ImportModInfo info)
{
  info.last_action_was_successful = false;
  if(!appIndexIsValid(info.app_id))
  {
    emit downloadFailed();
    return;
  }

  if(info.remote_request_url.empty())
  {
    auto download_url = handleExceptionsForFunction(
      static_cast<std::string (*)(const std::string&, long)>(nexus::Api::getDownloadUrl),
      info.remote_source,
      info.remote_file_id);
    if(!download_url)
    {
      emit downloadFailed();
      return;
    }
    info.remote_download_url = *download_url;
  }
  else
  {
    auto download_url = handleExceptionsForFunction(
      static_cast<std::string (*)(const std::string&)>(nexus::Api::getDownloadUrl),
      info.remote_request_url);
    if(!download_url)
    {
      emit downloadFailed();
      return;
    }
    info.remote_download_url = *download_url;
  }
  info.remote_download_url = QUrl(info.remote_download_url.c_str()).toEncoded().toStdString();

  auto init_successful = handleExceptionsForFunction(nexus::Api::initModInfo, info);
  if(!init_successful || !(*init_successful))
  {
    emit downloadFailed();
    return;
  }

  info.target_path = apps_[info.app_id].getDownloadDir();
  auto download_successful = handleExceptionsForFunction(performDownload, info, this);
  if(!download_successful)
  {
    emit downloadFailed();
    return;
  }

  info.last_action_was_successful = true;
  emit downloadComplete(info);
}

void ApplicationManager::checkForModUpdates(int app_id)
{
  if(appIndexIsValid(app_id))
    handleExceptions<&ModdedApplication::checkForModUpdates>(app_id);
  emit completedOperations();
}

void ApplicationManager::checkModsForUpdates(int app_id, const std::vector<int>& mod_ids)
{
  if(appIndexIsValid(app_id))
    handleExceptions<&ModdedApplication::checkModsForUpdates>(app_id, mod_ids);
  emit completedOperations();
}

void ApplicationManager::suppressUpdateNotification(int app_id, const std::vector<int>& mod_ids)
{
  if(appIndexIsValid(app_id))
    handleExceptions<&ModdedApplication::suppressUpdateNotification>(app_id, mod_ids);
  emit completedOperations();
}

void ApplicationManager::getExternalChanges(int app_id, int deployer, bool deploy)
{
  if(appIndexIsValid(app_id) && deployerIndexIsValid(app_id, deployer))
  {
    auto changes_info =
      handleExceptions(&ModdedApplication::getExternalChanges, apps_[app_id], deployer);
    if(!changes_info)
      emit completedOperations("Checking for external changes failed");
    else
      emit sendExternalChangesInfo(app_id, *changes_info, apps_[app_id].getNumDeployers(), deploy);
  }
  else
    emit completedOperations("Checking for external changes failed");
}

void ApplicationManager::keepOrRevertFileModifications(int app_id,
                                                       int deployer,
                                                       const FileChangeChoices& changes_to_keep,
                                                       bool deploy)
{
  if(appIndexIsValid(app_id) && deployerIndexIsValid(app_id, deployer))
  {
    const bool has_throw = handleExceptions<&ModdedApplication::keepOrRevertFileModifications>(
      app_id, deployer, changes_to_keep);
    if(has_throw)
      emit completedOperations("Applying external changes failed");
    else
      emit externalChangesHandled(app_id, deployer, apps_[app_id].getNumDeployers(), deploy);
  }
  else
    emit completedOperations("Applying external changes failed");
}

void ApplicationManager::exportAppConfiguration(int app_id,
                                                std::vector<int> deployers,
                                                QStringList auto_tags)
{
  std::vector<std::string> tag_vector;
  for(const auto& tag : auto_tags)
    tag_vector.push_back(tag.toStdString());
  if(appIndexIsValid(app_id))
    handleExceptions<&ModdedApplication::exportConfiguration>(app_id, deployers, tag_vector);
  emit completedOperations("Configuration exported");
}

void ApplicationManager::updateIgnoredFiles(int app_id, int deployer)
{
  if(appIndexIsValid(app_id) && deployerIndexIsValid(app_id, deployer))
    handleExceptions<&ModdedApplication::updateIgnoredFiles>(app_id, deployer);
  emit completedOperations("Ignore list updated");
}

void ApplicationManager::addModToIgnoreList(int app_id, int deployer, int mod_id)
{
  if(appIndexIsValid(app_id) && deployerIndexIsValid(app_id, deployer))
    handleExceptions<&ModdedApplication::addModToIgnoreList>(app_id, deployer, mod_id);
}

void ApplicationManager::applyModAction(int app_id, int deployer, int action, int mod_id)
{
  if(appIndexIsValid(app_id) && deployerIndexIsValid(app_id, deployer))
    handleExceptions<&ModdedApplication::applyModAction>(app_id, deployer, action, mod_id);
}

std::string ApplicationManager::currentTimestamp() const
{
  const std::time_t now = std::time(nullptr);
  std::tm local_time{};
  localtime_r(&now, &local_time);
  char buffer[32]{};
  std::strftime(buffer, sizeof(buffer), "%Y-%m-%d %H:%M:%S", &local_time);
  return std::string(buffer);
}

void ApplicationManager::checkDebugSessions()
{
  std::vector<DebugSessionSummary> sessions;
  for(int i = 0; i < apps_.size(); i++)
  {
    if(!apps_[i].hasDebugSession())
      continue;
    const DebugSession* session = apps_[i].debugSession();
    if(session == nullptr)
      continue;
    DebugSessionSummary summary;
    summary.app_id = i;
    summary.app_name = apps_[i].name();
    summary.command = apps_[i].command();
    summary.profile = session->profileIndex();
    summary.profile_name = session->profileName();
    sessions.push_back(std::move(summary));
  }
  emit debugSessionsFound(sessions);
}

void ApplicationManager::startDebugSession(int app_id)
{
  if(!appIndexIsValid(app_id))
  {
    emit debugSessionError(app_id, "Invalid application.");
    return;
  }
  bool created_session = false;
  try
  {
    apps_[app_id].startDebugSession();
    created_session = true;
    DebugSolveResult status = apps_[app_id].solveDebugSession();
    emitDebugReadyOrFinalize(app_id, status);
  }
  catch(const std::exception& error)
  {
    emit sendError("50/50 Debugging Error", error.what());
    if(created_session)
      cleanupFailedDebugSession(app_id);
    emit debugSessionError(app_id, QString(error.what()));
  }
  catch(...)
  {
    const QString message = "An unexpected error occurred while starting 50/50 debugging.";
    emit sendError("50/50 Debugging Error", message);
    if(created_session)
      cleanupFailedDebugSession(app_id);
    emit debugSessionError(app_id, message);
  }
}

void ApplicationManager::resumeDebugSession(int app_id)
{
  if(!appIndexIsValid(app_id))
  {
    emit debugSessionError(app_id, "Invalid application.");
    return;
  }
  try
  {
    const DebugSession* session = apps_[app_id].debugSession();
    if(session == nullptr)
      throw std::runtime_error("No persisted debugging session exists.");
    const int profile = session->profileIndex();
    if(profile < 0 || profile >= apps_[app_id].getProfileNames().size())
      throw std::runtime_error("The profile of the debugging session no longer exists.");
    apps_[app_id].setProfile(profile);
    DebugSolveResult status = apps_[app_id].solveDebugSession();
    emitDebugReadyOrFinalize(app_id, status);
  }
  catch(const std::exception& error)
  {
    emit sendError("50/50 Debugging Error", error.what());
    cleanupFailedDebugSession(app_id);
    emit debugSessionError(app_id, QString(error.what()));
  }
  catch(...)
  {
    const QString message = "An unexpected error occurred while resuming 50/50 debugging.";
    emit sendError("50/50 Debugging Error", message);
    cleanupFailedDebugSession(app_id);
    emit debugSessionError(app_id, message);
  }
}

void ApplicationManager::answerDebugSession(int app_id, bool worked)
{
  if(!appIndexIsValid(app_id))
  {
    emit debugSessionError(app_id, "Invalid application.");
    return;
  }
  try
  {
    DebugSolveResult current = apps_[app_id].solveDebugSession();
    if(current.type == DebugSolveResult::Type::NeedsTest)
    {
      apps_[app_id].recordDebugSessionTest(current.pending_config, worked);
      DebugSolveResult next = apps_[app_id].solveDebugSession();
      emitDebugReadyOrFinalize(app_id, next);
    }
    else
      emitDebugReadyOrFinalize(app_id, current);
  }
  catch(const std::exception& error)
  {
    emit sendError("50/50 Debugging Error", error.what());
    cleanupFailedDebugSession(app_id);
    emit debugSessionError(app_id, QString(error.what()));
  }
  catch(...)
  {
    const QString message = "An unexpected error occurred while processing the answer.";
    emit sendError("50/50 Debugging Error", message);
    cleanupFailedDebugSession(app_id);
    emit debugSessionError(app_id, message);
  }
}

void ApplicationManager::stopDebugSession(int app_id)
{
  if(!appIndexIsValid(app_id))
  {
    emit debugSessionError(app_id, "Invalid application.");
    return;
  }
  try
  {
    if(apps_[app_id].hasDebugSession())
    {
      const DebugSession* session = apps_[app_id].debugSession();
      if(session != nullptr)
      {
        const int profile = session->profileIndex();
        if(profile >= 0 && profile < apps_[app_id].getProfileNames().size())
          apps_[app_id].setProfile(profile);
      }
      apps_[app_id].restoreDebugSessionState();
      apps_[app_id].clearDebugSession();
    }
    emit debugSessionAborted(app_id);
  }
  catch(const std::exception& error)
  {
    emit sendError("50/50 Debugging Error", error.what());
    emit debugSessionError(app_id, QString(error.what()));
  }
  catch(...)
  {
    const QString message = "An unexpected error occurred while stopping 50/50 debugging.";
    emit sendError("50/50 Debugging Error", message);
    emit debugSessionError(app_id, message);
  }
}

void ApplicationManager::emitDebugReadyOrFinalize(int app_id, const DebugSolveResult& status)
{
  ModdedApplication& app = apps_[app_id];
  {
    const DebugSession* active_session = app.debugSession();
    if(active_session != nullptr)
    {
      const int profile = active_session->profileIndex();
      if(profile >= 0 && profile < app.getProfileNames().size() &&
         app.currentProfile() != profile)
        app.setProfile(profile);
    }
  }
  if(status.type == DebugSolveResult::Type::NeedsTest)
  {
    app.applyDebugSessionConfig(status.pending_config);
    app.saveDebugSessionFile();
    emit debugSessionReady(app_id, makeDebugPromptInfo(app_id, status));
    return;
  }

  const DebugSession* session = app.debugSession();
  if(session == nullptr)
    throw std::runtime_error("No active debugging session.");
  const DebugConclusion& conclusion = status.conclusion;
  DebugConclusionInfo info;
  info.no_solution = conclusion.no_solution;
  info.no_candidates = conclusion.no_candidates;

  if(conclusion.no_solution)
  {
    app.restoreDebugSessionState();
  }
  else if(!conclusion.no_candidates)
  {
    app.applyDebugSessionConfig(conclusion.working);
    std::vector<int> suspect_mod_ids;
    for(int root : conclusion.suspects)
    {
      const DebugUnit* unit = session->findUnit(root);
      if(unit == nullptr)
        continue;
      info.suspect_mods += static_cast<int>(unit->mod_ids.size());
      suspect_mod_ids.insert(suspect_mod_ids.end(), unit->mod_ids.begin(), unit->mod_ids.end());
    }
    app.addSuspectTagToMods(suspect_mod_ids);
  }
  for(int root : conclusion.working)
  {
    const DebugUnit* unit = session->findUnit(root);
    if(unit != nullptr && unit->candidate)
      info.known_good_mods += static_cast<int>(unit->mod_ids.size());
  }
  info.report = app.createDebugSessionReport(conclusion, currentTimestamp());
  app.clearDebugSession();
  emit debugSessionConcluded(app_id, info);
}

void ApplicationManager::cleanupFailedDebugSession(int app_id)
{
  if(!appIndexIsValid(app_id, false))
    return;
  try
  {
    if(!apps_[app_id].hasDebugSession())
      return;
    const DebugSession* session = apps_[app_id].debugSession();
    if(session != nullptr)
    {
      const int profile = session->profileIndex();
      if(profile >= 0 && profile < apps_[app_id].getProfileNames().size())
        apps_[app_id].setProfile(profile);
    }
    apps_[app_id].restoreDebugSessionState();
    apps_[app_id].clearDebugSession();
  }
  catch(...)
  {
  }
}

DebugPromptInfo ApplicationManager::makeDebugPromptInfo(int app_id,
                                                        const DebugSolveResult& status) const
{
  DebugPromptInfo info;
  const DebugSession* session = apps_[app_id].debugSession();
  if(session == nullptr)
    return info;
  info.test_number = static_cast<int>(session->tests().size()) + 1;
  info.total_candidate_mods = session->candidateModCount();
  info.enabled_mods = session->enabledModCount(status.pending_config);
  info.disabled_mods = info.total_candidate_mods - info.enabled_mods;
  info.interaction_phase = status.interaction_phase;
  if(status.interaction_phase)
  {
    const DebugUnit* unit = session->findUnit(status.suspect_root);
    if(unit != nullptr)
      info.suspect_name = unit->name;
  }
  info.can_launch = !apps_[app_id].command().empty();
  return info;
}
