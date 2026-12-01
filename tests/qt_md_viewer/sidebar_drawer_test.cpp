#include "sidebar_drawer.h"

#include <functional>

#include <QApplication>
#include <QKeyEvent>
#include <QLabel>
#include <QMouseEvent>
#include <QSignalSpy>
#include <QTest>
#include <QWidget>

#include <gtest/gtest.h>

// 侧栏抽屉：悬浮层、点外收起、Esc 收起、开合后内容归属正确
int main(int argc, char** argv) {
  qputenv("QT_QPA_PLATFORM", "offscreen");
  QApplication app(argc, argv);
  ::testing::InitGoogleTest(&argc, argv);
  return RUN_ALL_TESTS();
}

namespace {

// qWait 的简单包装：轮询条件直到成立或超时
void WaitUntil(const std::function<bool()>& condition) {
  for (int i = 0; i < 100 && !condition(); ++i) {
    QTest::qWait(5);
  }
}

// 宿主布局：活动栏 42px | 抽屉悬浮区 | 其它控件
struct Fixture {
  QWidget host;
  QWidget activity_bar;
  SidebarDrawer drawer{&activity_bar, &host};
  QWidget other;
  QWidget* content = nullptr;

  Fixture() {
    host.setObjectName(QStringLiteral("drawerHost"));
    host.resize(600, 400);
    activity_bar.setParent(&host);
    activity_bar.setGeometry(0, 0, 42, 400);
    other.setParent(&host);
    other.setGeometry(300, 0, 100, 100);
    content = new QLabel(QStringLiteral("panel"), &host);
    drawer.SetContent(content);
    host.show();
    QApplication::processEvents();
  }

  void PressOn(QWidget* target) {
    QMouseEvent press(QEvent::MouseButtonPress, target->rect().center(),
                      target->mapToGlobal(target->rect().center()),
                      Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(target, &press);
  }
};

}  // namespace

TEST(SidebarDrawerTest, OpenPinsGeometryAndContent) {
  Fixture f;
  f.drawer.Open(QRect(42, 0, 200, 400), /*animate=*/false);
  EXPECT_TRUE(f.drawer.is_open());
  EXPECT_EQ(f.drawer.geometry(), QRect(42, 0, 200, 400));
  EXPECT_EQ(f.content->parentWidget(), &f.drawer);
  EXPECT_TRUE(f.content->isVisible());

  // 内容保持完整宽度，被抽屉裁剪逐段露出
  EXPECT_EQ(f.content->width(), 200);
}

TEST(SidebarDrawerTest, CloseDetachesContent) {
  Fixture f;
  f.drawer.Open(QRect(42, 0, 200, 400), false);

  int closed = 0;
  QObject::connect(&f.drawer, &SidebarDrawer::Closed, [&closed] { ++closed; });
  f.drawer.Close(/*animate=*/false);
  EXPECT_FALSE(f.drawer.is_open());
  EXPECT_EQ(closed, 1);
  // 收起后由宿主取回内容（窗口侧是接回左外壳再隐藏）
  EXPECT_EQ(f.drawer.TakeContent(), f.content);
  EXPECT_EQ(f.content->parentWidget(), nullptr);
  EXPECT_FALSE(f.content->isVisible());
}

TEST(SidebarDrawerTest, OutsidePressRequestsCloseInsideDoesNot) {
  Fixture f;
  f.drawer.Open(QRect(42, 0, 200, 400), false);
  QSignalSpy spy(&f.drawer, &SidebarDrawer::CloseRequested);

  // 点在抽屉内容里：不收
  f.PressOn(f.content);
  EXPECT_EQ(spy.size(), 0);
  // 点在活动栏上：不算抽屉外，交给按钮自己的点击逻辑
  f.PressOn(&f.activity_bar);
  EXPECT_EQ(spy.size(), 0);
  // 点在其它控件上：请求收起
  f.PressOn(&f.other);
  EXPECT_EQ(spy.size(), 1);
}

TEST(SidebarDrawerTest, EscapeRequestsClose) {
  Fixture f;
  f.drawer.Open(QRect(42, 0, 200, 400), false);
  QSignalSpy spy(&f.drawer, &SidebarDrawer::CloseRequested);

  QKeyEvent escape(QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier);
  QApplication::sendEvent(f.content, &escape);
  EXPECT_EQ(spy.size(), 1);
}

TEST(SidebarDrawerTest, AnimatedOpenReachesDockRect) {
  Fixture f;
  f.drawer.Open(QRect(42, 0, 200, 400), /*animate=*/true);
  EXPECT_TRUE(f.drawer.is_open());
  // 动画进行中宽度从 0 长起；等它跑完必须落到位
  WaitUntil([&f] { return f.drawer.geometry().width() == 200; });
  EXPECT_EQ(f.drawer.geometry(), QRect(42, 0, 200, 400));
  EXPECT_TRUE(f.drawer.is_open());
  // 打开动画结束不能误触发收起
  QApplication::processEvents();
  EXPECT_TRUE(f.drawer.is_open());
}

TEST(SidebarDrawerTest, AnimatedCloseFinishesDetached) {
  Fixture f;
  f.drawer.Open(QRect(42, 0, 200, 400), false);
  f.drawer.Close(/*animate=*/true);
  WaitUntil([&f] { return !f.drawer.is_open(); });
  EXPECT_EQ(f.drawer.TakeContent(), f.content);
  EXPECT_EQ(f.content->parentWidget(), nullptr);
}

TEST(SidebarDrawerTest, PaintsOpaqueBackground) {
  Fixture f;
  // 抽屉悬浮在正文上方：没有内容面板也得是不透明的，否则透出正文
  SidebarDrawer bare(&f.activity_bar, &f.host);
  bare.Open(QRect(42, 0, 100, 100), false);
  const QImage frame = bare.grab().toImage();
  EXPECT_EQ(frame.pixelColor(50, 50).alpha(), 255);
}
