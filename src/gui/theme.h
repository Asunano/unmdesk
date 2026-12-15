#pragma once

#include <QString>
#include <QStyleFactory>
#include <QApplication>

// 统一视觉：M3 风格暗色主题。所有颜色集中在此，QSS 引用同名值。
namespace Theme
{
inline const char *accent() { return "#B69DFF"; }      // 主强调（紫）
inline const char *accentDim() { return "#4A3D6E"; }   // 强调按压/暗态
inline const char *bg() { return "#1A1B21"; }          // 窗口底
inline const char *surface() { return "#23242C"; }     // 面板
inline const char *surfaceHi() { return "#2C2D37"; }   // 面板悬停
inline const char *text() { return "#E4E1EC"; }        // 主文本
inline const char *textDim() { return "#9A97A8"; }     // 次文本
inline const char *ok() { return "#7BD88F"; }          // 运行中
inline const char *err() { return "#F28B82"; }         // 已停止/错误

inline QString qss()
{
    return QStringLiteral(R"(
QMainWindow, QDialog { background: %bg%; }
QWidget { color: %text%; font-size: 13px; }

QLabel#statusBadge {
    background: %surface%;
    border-radius: 8px;
    padding: 8px 14px;
    font-size: 14px;
    font-weight: 600;
}
QLabel#hintLabel { color: %textDim%; font-size: 12px; }

QPlainTextEdit#logView {
    background: %surface%;
    border: 1px solid %surfaceHi%;
    border-radius: 10px;
    padding: 8px;
    font-family: "Cascadia Mono", "Consolas", "JetBrains Mono", monospace;
    font-size: 12px;
    color: %textDim%;
    selection-background-color: %accentDim%;
}

QPushButton {
    background: %surface%;
    border: 1px solid %surfaceHi%;
    border-radius: 8px;
    padding: 8px 18px;
}
QPushButton:hover { background: %surfaceHi%; }
QPushButton:pressed { background: %accentDim%; }
QPushButton#primaryBtn {
    background: %accentDim%;
    border: 1px solid %accentDim%;
    color: %text%;
    font-weight: 600;
}
QPushButton#primaryBtn:hover { background: %accent%; color: #141318; }
QPushButton#primaryBtn:pressed { background: %accentDim%; }

QLineEdit, QSpinBox, QCheckBox { background: %surface%; border-radius: 6px; }
QLineEdit, QSpinBox { border: 1px solid %surfaceHi%; padding: 5px 8px; }
QLineEdit:focus, QSpinBox:focus { border-color: %accent%; }
QCheckBox::indicator { width: 16px; height: 16px; }

QScrollBar:vertical { background: %bg%; width: 10px; margin: 0; }
QScrollBar::handle:vertical { background: %surfaceHi%; border-radius: 5px; min-height: 30px; }
QScrollBar::handle:vertical:hover { background: %accentDim%; }
QScrollBar::add-line, QScrollBar::sub-line { height: 0; }

QMenu { background: %surface%; border: 1px solid %surfaceHi%; border-radius: 8px; padding: 6px; }
QMenu::item { padding: 6px 24px; border-radius: 6px; }
QMenu::item:selected { background: %accentDim%; }
)")
        .replace(QStringLiteral("%bg%"), QLatin1String(Theme::bg()))
        .replace(QStringLiteral("%surfaceHi%"), QLatin1String(Theme::surfaceHi()))
        .replace(QStringLiteral("%surface%"), QLatin1String(Theme::surface()))
        .replace(QStringLiteral("%textDim%"), QLatin1String(Theme::textDim()))
        .replace(QStringLiteral("%text%"), QLatin1String(Theme::text()))
        .replace(QStringLiteral("%accent%"), QLatin1String(Theme::accent()))
        .replace(QStringLiteral("%accentDim%"), QLatin1String(Theme::accentDim()));
}

// 应用主题（main 里调用一次）
inline void apply(QApplication &app)
{
    app.setStyle(QStyleFactory::create(QStringLiteral("Fusion")));
    QPalette pal;
    pal.setColor(QPalette::Window, QColor(Theme::bg()));
    pal.setColor(QPalette::WindowText, QColor(Theme::text()));
    pal.setColor(QPalette::Base, QColor(Theme::surface()));
    pal.setColor(QPalette::Text, QColor(Theme::text()));
    pal.setColor(QPalette::Button, QColor(Theme::surface()));
    pal.setColor(QPalette::ButtonText, QColor(Theme::text()));
    pal.setColor(QPalette::Highlight, QColor(Theme::accentDim()));
    pal.setColor(QPalette::HighlightedText, QColor(Theme::text()));
    app.setPalette(pal);
    app.setStyleSheet(qss());
}
} // namespace Theme
