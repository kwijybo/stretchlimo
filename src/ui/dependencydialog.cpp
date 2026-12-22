#include "dependencydialog.h"
#include "ui_dependencydialog.h"
#include <QScrollBar>


DependencyDialog::DependencyDialog(QWidget* parent) :
  QDialog(parent), ui(new Ui::DependencyDialog)
{
  ui->setupUi(this);
  connect(ui->button_box, &QDialogButtonBox::rejected, this, &QDialog::reject);
}

DependencyDialog::~DependencyDialog()
{
  delete ui;
}

void DependencyDialog::setupDialog(const DependencyCheckResult& result)
{
  const QString mod_name = QString::fromStdString(result.mod_name).toHtmlEscaped();
  QString html = "<p>The mod <b>" + mod_name +
                 "</b> has the following unsatisfied dependencies:</p><ul>";
  for(const auto& dependency : result.missing)
  {
    QString name = QString::fromStdString(dependency.name).toHtmlEscaped();
    const QString url = QString::fromStdString(dependency.url);
    if(url.startsWith("https://") || url.startsWith("http://"))
      name = "<a href=\"" + url.toHtmlEscaped() + "\">" + name + "</a>";
    html += "<li>" + name;
    if(!dependency.notes.empty())
      html += "<br /><i>" + QString::fromStdString(dependency.notes).toHtmlEscaped() + "</i>";
    html += "</li>";
  }
  html += "</ul><p>Click a dependency name to open its download page.</p>";
  ui->dependency_box->setHtml(html);
  ui->dependency_box->verticalScrollBar()->setValue(0);
}
