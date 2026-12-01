#include "sidebar_drawer.h"

#include <QApplication>
#include <QCoreApplication>
#include <QEvent>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPaintEvent>
#include <QPainter>
#include <QPropertyAnimation>
#include <QResizeEvent>

namespace {

constexpr int kDrawerAnimationMs = 180;

}  // namespace

SidebarDrawer::SidebarDrawer(QWidget* activity_bar, QWidget* parent)
    : QWidget(parent), activity_bar_(activity_bar) {
  setObjectName(QStringLiteral("sidebarDrawer"));
  animation_ = new QPropertyAnimation(this, "geometry", this);
  animation_->setDuration(kDrawerAnimationMs);
  animation_->setEasingCurve(QEasingCurve::OutCubic);
  connect(animation_, &QPropertyAnimation::finished, this, [this] {
    if (closing_) {
      FinishClose();
    }
  });
  hide();
}

void SidebarDrawer::SetContent(QWidget* content) {
  if (content_ == content) {
    return;
  }
  if (content_ != nullptr) {
    content_->setParent(nullptr);
  }
  content_ = content;
  if (content_ != nullptr) {
    content_->setParent(this);
    content_->setGeometry(0, 0, dock_rect_.width(), height());
    if (is_open_) {
      content_->show();
    }
  }
}

QWidget* SidebarDrawer::TakeContent() {
  QWidget* content = content_;
  content_ = nullptr;
  if (content != nullptr) {
    // setParent(nullptr) 会顺带隐藏，宿主接回去后自己决定显隐
    content->setParent(nullptr);
  }
  return content;
}

void SidebarDrawer::Open(const QRect& dock_rect, bool animate) {
  dock_rect_ = dock_rect;
  if (animation_->state() == QAbstractAnimation::Running) {
    animation_->stop();
  }
  if (!is_open_) {
    is_open_ = true;
    closing_ = false;
    setGeometry(dock_rect_);
    show();
    raise();
    if (!filter_installed_) {
      QCoreApplication::instance()->installEventFilter(this);
      filter_installed_ = true;
    }
  }
  if (content_ != nullptr) {
    content_->setGeometry(0, 0, dock_rect_.width(), dock_rect_.height());
    content_->show();
  }
  if (animate) {
    animation_->setStartValue(
        QRect(dock_rect_.x(), dock_rect_.y(), 0, dock_rect_.height()));
    animation_->setEndValue(dock_rect_);
    animation_->setDirection(QAbstractAnimation::Forward);
    animation_->start();
  } else {
    setGeometry(dock_rect_);
  }
}

void SidebarDrawer::Close(bool animate) {
  if (!is_open_) {
    return;
  }
  if (animate && animation_->state() != QAbstractAnimation::Running) {
    closing_ = true;
    animation_->setStartValue(geometry());
    animation_->setEndValue(
        QRect(geometry().x(), geometry().y(), 0, geometry().height()));
    animation_->setDirection(QAbstractAnimation::Forward);
    animation_->start();
    return;
  }
  FinishClose();
}

void SidebarDrawer::ResizeToHostHeight(int height) {
  if (!is_open_) {
    return;
  }
  dock_rect_.moveTop(0);
  dock_rect_.setHeight(height);
  if (animation_->state() != QAbstractAnimation::Running) {
    setGeometry(dock_rect_);
  }
}

void SidebarDrawer::FinishClose() {
  if (!is_open_) {
    return;
  }
  if (animation_->state() == QAbstractAnimation::Running) {
    animation_->stop();
  }
  if (filter_installed_) {
    QCoreApplication::instance()->removeEventFilter(this);
    filter_installed_ = false;
  }
  is_open_ = false;
  closing_ = false;
  hide();
  emit Closed();
}

bool SidebarDrawer::eventFilter(QObject* watched, QEvent* event) {
  if (!is_open_) {
    return QWidget::eventFilter(watched, event);
  }
  if (event->type() == QEvent::MouseButtonPress) {
    // 被忽略的按下会沿父链传播，notify 每一跳都是新的事件对象；
    // 只有 watched 是鼠标点下最深控件的那一跳才算真实点击
    auto* widget = qobject_cast<QWidget*>(watched);
    const auto* mouse = static_cast<const QMouseEvent*>(event);
    if (widget != nullptr &&
        QApplication::widgetAt(mouse->globalPos()) == widget) {
      const bool inside_drawer = widget == this || isAncestorOf(widget);
      const bool inside_activity_bar =
          widget == activity_bar_ ||
          (activity_bar_ != nullptr && activity_bar_->isAncestorOf(widget));
      if (!inside_drawer && !inside_activity_bar) {
        emit CloseRequested();
      }
    }
  } else if (event->type() == QEvent::KeyPress) {
    // 按键传播复用同一事件对象，按指针只处理第一跳
    if (event != handled_key_event_) {
      handled_key_event_ = event;
      if (static_cast<QKeyEvent*>(event)->key() == Qt::Key_Escape) {
        emit CloseRequested();
        // 不消费：焦点控件自己的 Esc 行为（清查找框等）照常执行
      }
    }
  } else {
    handled_key_event_ = nullptr;
  }
  return QWidget::eventFilter(watched, event);
}

void SidebarDrawer::paintEvent(QPaintEvent*) {
  // 面板自身不带底色：停靠时透的是窗口材质，抽屉悬浮在正文上，必须
  // 自己填成不透明（同 QuickOpenPopup 的做法），否则透出正文
  QPainter painter(this);
  QColor background = palette().color(QPalette::Base);
  background.setAlpha(255);
  painter.fillRect(rect(), background);
  QColor line = palette().color(QPalette::Mid);
  line.setAlpha(110);
  painter.fillRect(QRect(width() - 1, 0, 1, height()), line);
}

void SidebarDrawer::resizeEvent(QResizeEvent* event) {
  QWidget::resizeEvent(event);
  if (content_ != nullptr) {
    content_->setGeometry(0, 0, dock_rect_.width(), height());
  }
}
