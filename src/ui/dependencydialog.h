/*!
 * \file dependencydialog.h
 * \brief Header for the DependencyDialog class.
 */

#pragma once

#include "src/core/dependencycheck.h"
#include <QDialog>


namespace Ui
{
class DependencyDialog;
}

/*!
 * \brief Dialog used to display unsatisfied dependencies of a mod and links to their
 * download pages.
 */
class DependencyDialog : public QDialog
{
  Q_OBJECT

public:
  /*!
   * \brief Initializes the UI.
   * \param parent Parent for this widget, this is passed to the constructor of QDialog.
   */
  explicit DependencyDialog(QWidget* parent = nullptr);
  /*! \brief Deletes the UI. */
  ~DependencyDialog();

  /*!
   * \brief Initializes the dialog with the given dependency check result.
   * \param result Contains information about missing dependencies.
   */
  void setupDialog(const DependencyCheckResult& result);

private:
  /*! \brief Contains auto-generated UI elements. */
  Ui::DependencyDialog* ui;
};
