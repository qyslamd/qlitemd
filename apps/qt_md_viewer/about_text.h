#ifndef FILE_APPS_QT_MD_VIEWER_ABOUT_TEXT_H_
#define FILE_APPS_QT_MD_VIEWER_ABOUT_TEXT_H_

#include <QCoreApplication>
#include <QString>

// Rich text shown by the About dialog. The GitHub link is opened by the
// dialog's label via openExternalLinks.
inline QString AboutDialogHtml() {
  return QCoreApplication::translate(
      "MdViewerWindow",
      "qt_md_viewer — the Markdown viewer app of qlitemd.<br><br>"
      "UI font: MiSans (Xiaomi MiSans font license)<br><br>"
      "Author: zhouyonghua<br>"
      "Email: zhouyohu@163.com<br>"
      "GitHub: <a href=\"https://github.com/qyslamd/qlitemd\">"
      "github.com/qyslamd/qlitemd</a>");
}

#endif  // FILE_APPS_QT_MD_VIEWER_ABOUT_TEXT_H_
