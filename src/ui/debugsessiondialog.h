/*!
 * \file debugsessiondialog.h
 * \brief Header for the DebugSessionDialog class.
 */

#pragma once

#include "core/debugsession.h"
#include <QDialog>


class QCloseEvent;
class QLabel;
class QPlainTextEdit;
class QPushButton;
class QStackedWidget;

/*!
 * \brief Dialog used to ask for test results and to display the final 50/50 debugging report.
 */
class DebugSessionDialog : public QDialog
{
  Q_OBJECT

public:
  /*!
   * \brief Creates the dialog.
   * \param parent Parent widget.
   */
  explicit DebugSessionDialog(QWidget* parent = nullptr);
  /*!
   * \brief Shows the prompt page in a busy state while a configuration is being deployed.
   * \param message Status message to display.
   */
  void showBusy(const QString& message);
  /*!
   * \brief Shows the prompt for a deployed configuration and enables the answer buttons.
   * \param info Prompt information.
   */
  void showPrompt(const DebugPromptInfo& info);
  /*!
   * \brief Shows the final plain text report.
   * \param report Report text.
   */
  void showReport(const QString& report);
  /*! \brief Closes the dialog without asking the user to stop the session. */
  void forceClose();
  /*! \brief Returns true if the report page is currently displayed. */
  bool isReportMode() const;

signals:
  /*! \brief Emitted when the user reports that the game worked. */
  void worked();
  /*! \brief Emitted when the user reports that the game did not work. */
  void didNotWork();
  /*! \brief Emitted when the user requests to stop debugging. */
  void stopRequested();
  /*! \brief Emitted when the user wants to launch the game. */
  void launchRequested();
  /*! \brief Emitted when the user closes the report page. */
  void reportClosed();

protected:
  /*! \brief Intercepts closing the prompt page and treats it as a stop request. */
  void closeEvent(QCloseEvent* event) override;
  /*! \brief Emits reportClosed when the report is dismissed with Escape. */
  void reject() override;

private slots:
  /*! \brief Opens a file dialog and exports the report text. */
  void onExportClicked();

private:
  /*! \brief Stacked widget containing the prompt and report pages. */
  QStackedWidget* stack_ = nullptr;
  /*! \brief Main status label on the prompt page. */
  QLabel* status_label_ = nullptr;
  /*! \brief Detail label on the prompt page. */
  QLabel* detail_label_ = nullptr;
  /*! \brief Launch game button. */
  QPushButton* launch_button_ = nullptr;
  /*! \brief "Yes it worked" button. */
  QPushButton* yes_button_ = nullptr;
  /*! \brief "No it didn't" button. */
  QPushButton* no_button_ = nullptr;
  /*! \brief Stop button. */
  QPushButton* stop_button_ = nullptr;
  /*! \brief Report text edit. */
  QPlainTextEdit* report_text_ = nullptr;
  /*! \brief Export report button. */
  QPushButton* export_button_ = nullptr;
  /*! \brief Close report button. */
  QPushButton* close_button_ = nullptr;
  /*! \brief True while the report page is displayed. */
  bool report_mode_ = false;
};
