#include "debugstartdialog.h"
#include <QCheckBox>
#include <QDialogButtonBox>
#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>


DebugStartDialog::DebugStartDialog(bool can_launch, QWidget* parent) : QDialog(parent)
{
  setWindowTitle("Assisted 50/50 Debugging");
  auto* layout = new QVBoxLayout(this);
  auto* info_label = new QLabel(
    "This will find mods that prevent the game from working by disabling and deploying subsets "
    "of the currently enabled mods.\n\n"
    "Mods that are already disabled are excluded, will never be enabled, and are not tested.\n\n"
    "Known mod dependencies from NexusMods requirements and plugin metadata are respected: "
    "dependents are not left enabled without their required mods.\n\n"
    "Each test deploys a configuration and then asks whether the game worked. You can stop at "
    "any time; the mod enabled state from before the session will be restored.\n\n"
    "Start only while the game is currently failing with the enabled mods deployed.",
    this);
  info_label->setWordWrap(true);
  layout->addWidget(info_label);

  auto_launch_checkbox_ = new QCheckBox("Launch game automatically after each deployment", this);
  auto_launch_checkbox_->setChecked(can_launch);
  auto_launch_checkbox_->setEnabled(can_launch);
  if(!can_launch)
    auto_launch_checkbox_->setToolTip("No launch command is configured for this application.");
  layout->addWidget(auto_launch_checkbox_);

  auto* button_box = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
  button_box->button(QDialogButtonBox::Ok)->setText("Start");
  connect(button_box, &QDialogButtonBox::accepted, this, &QDialog::accept);
  connect(button_box, &QDialogButtonBox::rejected, this, &QDialog::reject);
  layout->addWidget(button_box);
}

bool DebugStartDialog::autoLaunch() const
{
  return auto_launch_checkbox_->isEnabled() && auto_launch_checkbox_->isChecked();
}
