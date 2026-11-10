#include "modlistmodel.h"
#include "colors.h"
#include <QApplication>
#include <QDebug>
#include <QIcon>
#include <QPainter>
#include <QTableView>
#include <ranges>
#include <unordered_set>


namespace str = std::ranges;


ModListModel::ModListModel(ModListProxyModel* proxy, QObject* parent) :
  QAbstractItemModel(parent), proxy_model_(proxy)
{}

QVariant ModListModel::headerData(int section, Qt::Orientation orientation, int role) const
{
  if(role == Qt::TextAlignmentRole && section == deployers_col)
    return Qt::AlignLeft;
  if(role == Qt::DisplayRole)
  {
    if(orientation == Qt::Orientation::Vertical)
      return QString::number(section + 1);
    if(section == action_col)
      return QString("Action");
    if(section == name_col)
      return QString("Name");
    if(section == version_col)
      return QString("Version");
    if(section == id_col)
      return QString("ID");
    if(section == time_col)
      return QString("Installation Time");
    if(section == size_col)
      return QString("Size");
    if(section == deployers_col)
      return QString("Deployers");
    if(section == tags_col)
      return QString("Tags");
  }
  return QVariant();
}

int ModListModel::rowCount(const QModelIndex& parent) const
{
  if(parent.column() > 0)
    return 0;
  if(!parent.isValid())
    return roots_.size();
  const int node = parent.internalId();
  if(node < 0 || node >= nodes_.size())
    return 0;
  return nodes_[node].children.size();
}

int ModListModel::columnCount(const QModelIndex& parent) const
{
  return 8;
}

QModelIndex ModListModel::index(int row, int column, const QModelIndex& parent) const
{
  if(row < 0 || column < 0 || column >= columnCount(parent))
    return QModelIndex();
  if(!parent.isValid())
  {
    if(row >= roots_.size())
      return QModelIndex();
    return indexForNode(roots_[row], column);
  }
  if(parent.column() > 0)
    return QModelIndex();
  const int parent_node = parent.internalId();
  if(parent_node < 0 || parent_node >= nodes_.size() ||
     row >= nodes_[parent_node].children.size())
    return QModelIndex();
  return indexForNode(nodes_[parent_node].children[row], column);
}

QModelIndex ModListModel::parent(const QModelIndex& index) const
{
  if(!index.isValid())
    return QModelIndex();
  const int node = index.internalId();
  if(node < 0 || node >= nodes_.size() || nodes_[node].parent < 0)
    return QModelIndex();
  return indexForNode(nodes_[node].parent);
}

QModelIndex ModListModel::indexForNode(int node, int column) const
{
  if(node < 0 || node >= nodes_.size())
    return QModelIndex();
  return createIndex(nodes_[node].row, column, quintptr(node));
}

QVariant ModListModel::data(const QModelIndex& index, int role) const
{
  if(!index.isValid())
    return QVariant();
  const int node = index.internalId();
  if(node < 0 || node >= nodes_.size())
    return QVariant();
  const auto& info = nodes_[node].info;
  const int mod_id = info.mod.id;
  const int col = index.column();

  if(role == icon_role && col == action_col)
    return QIcon::fromTheme("user-trash");

  if(role == Qt::DisplayRole || role == sort_role)
  {
    if(col == name_col)
      return QString::fromStdString(info.mod.name);
    if(col == version_col)
      return QString::fromStdString(info.mod.version);
    if(col == id_col && role == Qt::DisplayRole)
      return QString::number(mod_id);
    if(col == id_col && role == sort_role)
      return mod_id;
    if(col == time_col)
    {
      std::stringstream ss;
      ss << std::put_time(std::localtime(&info.mod.install_time), "%F %T");
      return QString::fromStdString(ss.str());
    }
    if(col == size_col)
      return mod_size_strings_.at(mod_id);
    if(col == deployers_col)
    {
      QStringList deployers;
      for(const auto& depl : info.deployers)
        deployers.append(depl.c_str());
      return deployers.join(", ");
    }
    if(col == tags_col)
    {
      QStringList tags;
      for(const auto& tag : manual_tag_map_.at(mod_id))
        tags.append(tag.c_str());
      for(const auto& tag : auto_tag_map_.at(mod_id))
        tags.append(tag.c_str());
      tags.sort(Qt::CaseInsensitive);
      if(modHasUpdate(node))
        tags.insert(0, "[Has Update]");
      return tags.join(", ");
    }
  }
  if(role == Qt::ForegroundRole)
  {
    if(modHasUpdate(node))
      return QBrush(colors::GREEN);
  }
  if(role == version_list_role)
  {
    if(col == version_col)
    {
      const int group = info.group;
      if(group >= 0)
        return group_versions_.at(group);
      else
        return QStringList(info.mod.version.c_str());
    }
  }
  if(role == mod_id_role)
    return mod_id;
  if(role == active_index_role)
  {
    if(info.group < 0)
      return -1;
    return active_group_members_.at(info.group);
  }
  if(role == mod_name_role)
    return info.mod.name.c_str();
  if(role == group_members_role)
  {
    QVariant var;
    if(info.group < 0)
      var.setValue<std::vector<int>>(std::vector<int>{});
    else
      var.setValue<std::vector<int>>(groups_.at(info.group));
    return var;
  }
  if(role == mod_group_role)
    return info.group;
  if(role == parent_mod_id_role)
    return info.mod.parent_mod_id;
  if(role == deployer_ids_role)
  {
    QVariant var;
    var.setValue<std::vector<int>>(info.deployer_ids);
    return var;
  }
  if(role == statuses_role)
  {
    QVariant var;
    var.setValue<std::vector<bool>>(info.deployer_statuses);
    return var;
  }
  if(role == manual_tags_role)
  {
    QStringList tags;
    for(const auto& tag : manual_tag_map_.at(mod_id))
      tags.append(tag.c_str());
    return tags;
  }
  if(role == auto_tags_role)
  {
    QStringList tags;
    for(const auto& tag : auto_tag_map_.at(mod_id))
      tags.append(tag.c_str());
    return tags;
  }
  if(role == local_source_role)
    return info.mod.local_source.c_str();
  if(role == remote_source_role)
    return info.mod.remote_source.c_str();
  if(role == has_update_role)
    return modHasUpdate(node);
  if(role == mod_size_role)
  {
    QVariant var;
    var.setValue<unsigned long>(info.mod.size_on_disk);
    return var;
  }
  if(role == mod_version_role)
    return info.mod.version.c_str();
  return QVariant();
}

QVariant ModListModel::data(int role, int row, int col) const
{
  if(row < 0 || row >= flat_nodes_.size())
    return QVariant();
  return data(indexForNode(flat_nodes_[row], col), role);
}

Qt::ItemFlags ModListModel::flags(const QModelIndex& index) const
{
  if(!index.isValid())
    return Qt::NoItemFlags;
  if(is_editable_ && (index.column() == 2 || index.column() == 1))
    return QAbstractItemModel::flags(index) | Qt::ItemIsEditable;
  return QAbstractItemModel::flags(index) & ~Qt::ItemIsEditable;
}

void ModListModel::setModInfo(const std::vector<ModInfo>& mods)
{
  beginResetModel();
  mods_ = mods;
  nodes_.clear();
  roots_.clear();
  flat_nodes_.clear();
  id_to_node_.clear();
  groups_.clear();
  group_map_.clear();
  group_versions_.clear();
  active_group_members_.clear();
  deployer_statuses_.clear();
  manual_tag_map_.clear();
  auto_tag_map_.clear();
  mod_size_strings_.clear();

  std::map<int, bool> is_visible;
  for(const auto& info : mods)
  {
    deployer_statuses_[info.mod.id] = info.deployer_statuses;
    if(info.group >= 0)
    {
      group_map_[info.mod.id] = info.group;
      if(!groups_.contains(info.group))
      {
        groups_[info.group] = { info.mod.id };
        group_versions_[info.group] = QStringList(info.mod.version.c_str());
      }
      else
      {
        groups_[info.group].push_back(info.mod.id);
        group_versions_[info.group].append(info.mod.version.c_str());
      }
      if(info.is_active_group_member)
        active_group_members_[info.group] = groups_[info.group].size() - 1;
    }
    is_visible[info.mod.id] = info.is_active_group_member || info.group < 0;

    manual_tag_map_[info.mod.id] = info.manual_tags;
    auto_tag_map_[info.mod.id] = info.auto_tags;

    unsigned long size = info.mod.size_on_disk;
    unsigned long last_size = 0;
    int exp = 0;
    const std::vector<QString> units{ "B", "KiB", "MiB", "GiB", "TiB", "PiB", "EiB" };
    QString size_string = "";
    while(size > 1024 && exp < units.size())
    {
      last_size = size;
      size /= 1024;
      exp++;
    }
    last_size /= 1.024;
    size_string = QString::number(size);
    const int first_digit = (last_size / 100) % 10;
    const int second_digit = (last_size / 10) % 10;
    if(first_digit != 0 || second_digit != 0)
      size_string += "." + QString::number(first_digit);
    if(second_digit != 0)
      size_string += QString::number(second_digit);
    size_string += " " + units[exp];
    mod_size_strings_[info.mod.id] = size_string;
  }

  for(const auto& info : mods)
  {
    if(!is_visible[info.mod.id])
      continue;
    id_to_node_[info.mod.id] = nodes_.size();
    nodes_.push_back(Node(info));
  }

  auto creates_cycle = [this](int child_id, int parent_id)
  {
    std::unordered_set<int> visited;
    int current = parent_id;
    while(current != -1 && visited.insert(current).second)
    {
      if(current == child_id)
        return true;
      auto iter = id_to_node_.find(current);
      if(iter == id_to_node_.end())
        break;
      current = nodes_[iter->second].info.mod.parent_mod_id;
    }
    return false;
  };

  for(int i = 0; i < nodes_.size(); i++)
  {
    const int mod_id = nodes_[i].info.mod.id;
    const int parent_id = nodes_[i].info.mod.parent_mod_id;
    const auto parent_iter = id_to_node_.find(parent_id);
    if(parent_id != -1 && parent_iter != id_to_node_.end() &&
       !creates_cycle(mod_id, parent_id))
      nodes_[i].parent = parent_iter->second;
    if(nodes_[i].parent >= 0)
    {
      auto& parent_node = nodes_[nodes_[i].parent];
      nodes_[i].row = parent_node.children.size();
      parent_node.children.push_back(i);
    }
    else
    {
      nodes_[i].row = roots_.size();
      roots_.push_back(i);
    }
    flat_nodes_.push_back(i);
  }
  endResetModel();
}

const std::map<int, int>& ModListModel::getGroupMap() const
{
  return group_map_;
}

const std::vector<ModInfo>& ModListModel::getModInfo() const
{
  return mods_;
}

bool ModListModel::isEditable() const
{
  return is_editable_;
}

void ModListModel::setIsEditable(bool is_editable)
{
  is_editable_ = is_editable;
}

bool ModListModel::modHasUpdate(int node) const
{
  if(node < 0 || node >= nodes_.size())
    return false;
  const auto& mod = nodes_[node].info.mod;
  return mod.remote_update_time > mod.install_time &&
         mod.remote_update_time > mod.suppress_update_time;
}
