#ifndef FILE_APPS_QT_MD_VIEWER_SIDEBAR_DRAWER_H_
#define FILE_APPS_QT_MD_VIEWER_SIDEBAR_DRAWER_H_

#include <QRect>
#include <QWidget>

class QPropertyAnimation;

// 侧栏的抽屉形态：活动栏右侧的悬浮层，临时承载 SidePanel。
// 打开期间接管应用级事件过滤——点击抽屉与活动栏之外、或按 Esc 时只发
// CloseRequested，由宿主决定收起；点击活动栏不算抽屉外，交给按钮自己处理。
class SidebarDrawer : public QWidget {
  Q_OBJECT

 public:
  explicit SidebarDrawer(QWidget* activity_bar, QWidget* parent = nullptr);

  // 面板临时换父到抽屉；抽屉负责几何：左缘固定、内容保持完整宽度，
  // 开合动画只动抽屉自身宽度，内容被裁剪逐段露出
  void SetContent(QWidget* content);
  QWidget* TakeContent();

  bool is_open() const { return is_open_; }
  // dock_rect 是抽屉展开后的目标几何；animate=false 时直接落位
  void Open(const QRect& dock_rect, bool animate);
  void Close(bool animate);
  // 宿主尺寸变化时保持抽屉高度贴合
  void ResizeToHostHeight(int height);

 signals:
  void CloseRequested();
  void Closed();

 protected:
  bool eventFilter(QObject* watched, QEvent* event) override;
  void paintEvent(QPaintEvent* event) override;
  void resizeEvent(QResizeEvent* event) override;

 private:
  void FinishClose();

  QWidget* activity_bar_ = nullptr;
  QWidget* content_ = nullptr;
  QPropertyAnimation* animation_ = nullptr;
  QRect dock_rect_;
  bool is_open_ = false;
  bool closing_ = false;
  bool filter_installed_ = false;
  // Esc 等按键传播复用同一事件对象，按指针只处理第一跳
  const QEvent* handled_key_event_ = nullptr;
};

#endif  // FILE_APPS_QT_MD_VIEWER_SIDEBAR_DRAWER_H_
