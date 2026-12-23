#include "debugsessiondialog.h"
#include <QCloseEvent>
#include <QFile>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QLabel>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QStackedWidget>
#include <QTextStream>
#include <QVBoxLayout>


DebugSessionDialog::DebugSessionDialog(QWidget* parent) : QDialog(parent)
{
  setWindowTitle("Assisted 50/50 Debugging");
  resize(560, 340);
  auto* layout = new QVBoxLayout(this);
  stack_ = new QStackedWidget(this);
  layout->addWidget(stack_);

  auto* prompt_page = new QWidget(this);
  auto* prompt_layout = new QVBoxLayout(prompt_page);
  status_label_ = new QLabel(prompt_page);
  status_label_->setWordWrap(true);
  detail_label_ = new QLabel(prompt_page);
  detail_label_->setWordWrap(true);
  prompt_layout->addWidget(status_label_);
  prompt_layout->addWidget(detail_label_);
  prompt_layout->addStretch();

  auto* launch_row = new QHBoxLayout();
  launch_button_ = new QPushButton("Launch Game", prompt_page);
  launch_row->addWidget(launch_button_);
  launch_row->addStretch();
  prompt_layout->addLayout(launch_row);

  auto* answer_row = new QHBoxLayout();
  yes_button_ = new QPushButton("Yes it worked", prompt_page);
  no_button_ = new QPushButton("No it didn't", prompt_page);
  stop_button_ = new QPushButton("Stop", prompt_page);
  answer_row->addWidget(yes_button_);
  answer_row->addWidget(no_button_);
  answer_row->addStretch();
  answer_row->addWidget(stop_button_);
  prompt_layout->addLayout(answer_row);
  stack_->addWidget(prompt_page);

  auto* report_page = new QWidget(this);
  auto* report_layout = new QVBoxLayout(report_page);
  report_text_ = new QPlainTextEdit(report_page);
  report_text_->setReadOnly(true);
  report_layout->addWidget(report_text_);
  auto* report_buttons = new QHBoxLayout();
  export_button_ = new QPushButton("Export...", report_page);
  close_button_ = new QPushButton("Close", report_page);
  report_buttons->addStretch();
  report_buttons->addWidget(export_button_);
  report_buttons->addWidget(close_button_);
  report_layout->addLayout(report_buttons);
  stack_->addWidget(report_page);

  connect(launch_button_, &QPushButton::clicked, this, &DebugSessionDialog::launchRequested);
  connect(yes_button_, &QPushButton::clicked, this, &DebugSessionDialog::worked);
  connect(no_button_, &QPushButton::clicked, this, &DebugSessionDialog::didNotWork);
  connect(stop_button_, &QPushButton::clicked, this, &DebugSessionDialog::stopRequested);
  connect(export_button_, &QPushButton::clicked, this, &DebugSessionDialog::onExportClicked);
  connect(close_button_, &QPushButton::clicked, this, &DebugSessionDialog::close);
}

void DebugSessionDialog::showBusy(const QString& message)
{
  report_mode_ = false;
  setWindowTitle("Assisted 50/50 Debugging");
  resize(560, 340);
  stack_->setCurrentIndex(0);
  status_label_->setText(message);
  detail_label_->clear();
  launch_button_->setEnabled(false);
  yes_button_->setEnabled(false);
  no_button_->setEnabled(false);
  stop_button_->setEnabled(false);
}

void DebugSessionDialog::showPrompt(const DebugPromptInfo& info)
{
  report_mode_ = false;
  stack_->setCurrentIndex(0);
  if(info.interaction_phase)
  {
    status_label_->setText(QString("Test %1: finding interaction partners for suspect \"%2\".")
                             .arg(info.test_number)
                             .arg(QString::fromStdString(info.suspect_name)));
  }
  else
  {
    status_label_->setText(QString("Test %1: testing %2 of %3 candidate mods.")
                             .arg(info.test_number)
                             .arg(info.enabled_mods)
                             .arg(info.total_candidate_mods));
  }
  detail_label_->setText(
    QString("%1 candidate mods enabled, %2 disabled.\n"
            "The configuration has been deployed. Launch the game, then close it and tell us "
            "whether it worked.")
      .arg(info.enabled_mods)
      .arg(info.disabled_mods));
  launch_button_->setEnabled(info.can_launch);
  yes_button_->setEnabled(true);
  no_button_->setEnabled(true);
  stop_button_->setEnabled(true);
}

void DebugSessionDialog::showReport(const QString& report)
{
  report_mode_ = true;
  stack_->setCurrentIndex(1);
  report_text_->setPlainText(report);
  setWindowTitle("50/50 Debugging Report");
  resize(720, 560);
}

void DebugSessionDialog::forceClose()
{
  report_mode_ = false;
  accept();
}

bool DebugSessionDialog::isReportMode() const
{
  return report_mode_;
}

void DebugSessionDialog::closeEvent(QCloseEvent* event)
{
  if(report_mode_)
  {
    event->accept();
    emit reportClosed();
    return;
  }
  emit stopRequested();
  event->ignore();
}

void DebugSessionDialog::reject()
{
  if(report_mode_)
  {
    emit reportClosed();
  }
  QDialog::reject();
}

void DebugSessionDialog::onExportClicked()
{
  const QString path = QFileDialog::getSaveFileName(
    this, "Export 50/50 Debugging Report", "stretch-limo-5050-report.txt", "Text files (*.txt);;All files (*)");
  if(path.isEmpty())
    return;
  QFile file(path);
  if(!file.open(QIODevice::WriteOnly | QIODevice::Text))
  {
    QMessageBox::warning(this,
                         "Export Failed",
                         "Could not write report to \"" + path + "\": " + file.errorString());
    return;
  }
  QTextStream stream(&file);
  stream << report_text_->toPlainText();
}
