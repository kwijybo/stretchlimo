/*!
 * \file debugstartdialog.h
 * \brief Header for the DebugStartDialog class.
 */

#pragma once

#include <QDialog>


class QCheckBox;

/*!
 * \brief Confirmation dialog shown before starting assisted 50/50 debugging.
 */
class DebugStartDialog : public QDialog
{
  Q_OBJECT

public:
  /*!
   * \brief Creates the start dialog.
   * \param can_launch If false: Disable and uncheck the auto-launch option.
   * \param parent Parent widget.
   */
  explicit DebugStartDialog(bool can_launch, QWidget* parent = nullptr);
  /*! \brief Returns true if the game should be launched automatically after deploying. */
  bool autoLaunch() const;

private:
  /*! \brief Checkbox controlling automatic game launch. */
  QCheckBox* auto_launch_checkbox_ = nullptr;
};
