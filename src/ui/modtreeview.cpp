#include "modtreeview.h"
#include "modlistmodel.h"
#include "modlistproxymodel.h"
#include <QDebug>
#include <QGuiApplication>
#include <QMimeData>
#include <ranges>

namespace str = std::ranges;


ModTreeView::ModTreeView(QWidget* parent) : QTreeView(parent)
{
  setMouseTracking(true);
  setRootIsDecorated(true);
  setItemsExpandable(true);
  setExpandsOnDoubleClick(false);
  setSelectionMode(QAbstractItemView::ExtendedSelection);
  setSelectionBehavior(QAbstractItemView::SelectRows);
  setTreePosition(ModListModel::name_col);
}

void ModTreeView::dropEvent(QDropEvent* event)
{
  const QMimeData* mime_data = event->mimeData();
  if(mime_data->hasUrls())
    emit modAdded(mime_data->urls());
}

void ModTreeView::dragEnterEvent(QDragEnterEvent* event)
{
  event->acceptProposedAction();
}

void ModTreeView::dragLeaveEvent(QDragLeaveEvent* event)
{
  event->accept();
}

void ModTreeView::dragMoveEvent(QDragMoveEvent* event)
{
  event->acceptProposedAction();
}

void ModTreeView::mousePressEvent(QMouseEvent* event)
{
  QTreeView::mousePressEvent(event);
  mouse_down_row_ = indexAt(event->pos()).row();
}

void ModTreeView::mouseReleaseEvent(QMouseEvent* event)
{
  const auto index = indexAt(event->pos());
  const int event_row = index.row();
  const int event_col = index.column();
  if(event_col == 0 && index.isValid() && event_row == mouse_down_row_)
  {
    if(enable_buttons_)
      emit modRemoved(model()->data(index, ModListModel::mod_id_role).toInt(),
                      model()->data(index, ModListModel::mod_name_role).toString());
  }
  else if(event_col == ModListModel::version_col && event->button() == Qt::LeftButton &&
          columnViewportPosition(event_col) + columnWidth(event_col) - 18 < event->x() &&
          static_cast<ModListProxyModel*>(model())->isEditable())
    edit(model()->index(event_row, event_col, model()->parent(index)));
}

int ModTreeView::getNumSelectedRows() const
{
  return selectionModel()->selectedRows(0).size();
}

std::vector<int> ModTreeView::getSelectedModIds() const
{
  const auto indices = selectionModel()->selectedIndexes();
  std::vector<int> mod_ids;
  for(const auto& index : indices)
  {
    const int mod_id = index.data(ModListModel::mod_id_role).toInt();
    if(str::find(mod_ids, mod_id) == mod_ids.end())
      mod_ids.push_back(mod_id);
  }
  return mod_ids;
}

QModelIndexList ModTreeView::getSelectedRowIndices() const
{
  return selectionModel()->selectedRows(0);
}

void ModTreeView::mouseDoubleClickEvent(QMouseEvent* event)
{
  const auto index = indexAt(event->pos());
  const int event_row = index.row();
  const int event_col = index.column();
  if(event->button() == Qt::LeftButton && event_row == mouse_down_row_ &&
     (event_col == ModListModel::name_col ||
      event_col == ModListModel::version_col &&
        columnViewportPosition(event_col) + columnWidth(event_col) - 18 >= event->x()) &&
     static_cast<ModListProxyModel*>(model())->isEditable())
    edit(model()->index(event_row, event_col, model()->parent(index)));
}

QModelIndex ModTreeView::moveCursor(CursorAction cursorAction, Qt::KeyboardModifiers modifiers)
{
  return currentIndex();
}

bool ModTreeView::enableButtons() const
{
  return enable_buttons_;
}

void ModTreeView::setEnableButtons(bool enabled)
{
  enable_buttons_ = enabled;
}
