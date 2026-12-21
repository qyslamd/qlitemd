#include "about_text.h"

#include <QCoreApplication>
#include <QString>

#include <gtest/gtest.h>

int main(int argc, char** argv) {
  QCoreApplication app(argc, argv);
  ::testing::InitGoogleTest(&argc, argv);
  return RUN_ALL_TESTS();
}

TEST(AboutTextTest, ContainsClickableGitHubLink) {
  const QString html = AboutDialogHtml();
  EXPECT_TRUE(html.contains(
      QStringLiteral("<a href=\"https://github.com/qyslamd/qlitemd\">")));
  EXPECT_TRUE(html.contains(QStringLiteral("github.com/qyslamd/qlitemd")));
}
