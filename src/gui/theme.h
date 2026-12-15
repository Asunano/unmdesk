#pragma once

#include <QString>
#include <QColor>
#include <QStyleFactory>
#include <QApplication>
#include <QSettings>

// 双主题（深/浅）。颜色成对集中在此，QSS 由同一模板生成。
namespace Theme
{
struct C
{
    const char *bg, *side, *surface, *surfaceHi, *line, *text, *dim,
               *accent, *accentDim, *ok, *err, *warn, *glowOk, *heroTint;
};

inline C dark()
{
    return {"#16161C", "#121218", "#1E1F26", "#2A2B34", "#30313B",
            "#E7E5EE", "#9592A4", "#B69DFF", "#3E3358",
            "#7BD88F", "#F28B82", "#F5C46B", "rgba(123,216,143,0.22)", "#1A1C2E"};
}
inline C light()
{
    return {"#F7F6FA", "#EFEDF5", "#FFFFFF", "#ECEAF2", "#DDD9E6",
            "#1C1B22", "#6E6B7B", "#6D4FC2", "#E4DBF8",
            "#1B9A55", "#C74E42", "#C99132", "rgba(27,154,85,0.18)", "#F0EDF8"};
}

inline QString sub(const char *key, const C &c)
{
    return QColor(c.bg).name(); // 占位，实际替换见 qss()
}

inline QString qss(const C &c)
{
    QString t = QStringLiteral(R"(
QMainWindow, QDialog { background: %bg%; }
QWidget { color: %text%; font-size: 13px; }

/* 侧栏 */
QWidget#side { background: %side%; }
QPushButton#nav {
    background: transparent; border: none; border-radius: 10px;
    padding: 10px 14px; text-align: left; color: %dim%; font-size: 13px;
}
QPushButton#nav:hover { background: %surface%; color: %text%; }
QPushButton#nav:checked { background: %accentDim%; color: %text%; font-weight: 600; }
QLabel#brand { font-size: 14px; font-weight: 600; }
QLabel#foot { font-size: 11px; color: %dim%; }
QPushButton#themeBtn {
    background: %surface%; border: 1px solid %line%; border-radius: 10px;
    padding: 9px 14px; text-align: left; color: %dim%; font-size: 12.5px;
}
QPushButton#themeBtn:hover { color: %text%; border-color: %accent%; }

/* 状态页 */
QLabel#badge {
    border-radius: 17px; padding: 6px 16px; font-size: 12px; letter-spacing: 1px;
    color: %ok%; background: rgba(123,216,143,0.08); border: 1px solid rgba(123,216,143,0.25);
}
QLabel#badge.off {
    color: %err%; background: rgba(242,139,130,0.08); border: 1px solid rgba(242,139,130,0.3);
}
QLabel#heroTitle { color: %dim%; font-size: 13px; letter-spacing: 2px; }
QLabel#addr {
    font-family: "Cascadia Mono","Consolas",monospace; font-size: 34px; font-weight: 700;
    padding: 6px 24px; border-radius: 14px;
}
QLabel#addr:hover { background: %accentDim%; }
QLabel#sub { color: %dim%; font-size: 12px; }
QPushButton#power {
    border-radius: 44px; border: 2px solid %ok%; color: %ok%;
    background: rgba(123,216,143,0.1); font-size: 28px; font-weight: 700;
}
QPushButton#power:hover { background: %glow%; }
QPushButton#power.stop {
    border-color: %err%; color: %err%; background: rgba(242,139,130,0.1);
}

/* 日志页 */
QPlainTextEdit#logView {
    background: %surface%; border: 1px solid %line%; border-radius: 14px;
    padding: 10px 14px; font-family: "Cascadia Mono","Consolas",monospace;
    font-size: 12px; color: %dim%; selection-background-color: %accentDim%;
}
QLabel#pageHd { color: %dim%; font-size: 12.5px; }

/* 配置页 */
QWidget#formCard { background: %surface%; border: 1px solid %line%; border-radius: 14px; }
QLabel#frow { color: %dim%; font-size: 13px; }
QLineEdit, QSpinBox { background: %surfaceHi%; border: 1px solid %line%;
    border-radius: 8px; padding: 8px 12px; color: %text%; font-size: 13px; }
QLineEdit:focus, QSpinBox:focus { border-color: %accent%; }
QLabel#section { color: %dim%; font-size: 12px; font-weight: 600; letter-spacing: 1px; }

/* 开关（QCheckBox 伪滑钮） */
QCheckBox::indicator {
    width: 40px; height: 22px; border-radius: 11px;
    background: %line%;
}
QCheckBox::indicator:checked { background: %accent%; }
QCheckBox::indicator:disabled { background: %surfaceHi%; }

QPushButton#sbtn {
    background: %surfaceHi%; border: 1px solid %line%; border-radius: 9px;
    padding: 9px 22px; font-size: 13px; color: %text%;
}
QPushButton#sbtn:hover { border-color: %accent%; }
QPushButton#saveBtn { background: %accentDim%; border-color: %accentDim%;
    color: %accent%; font-weight: 600; }
QPushButton#saveBtn:hover { background: %accent%; color: #fff; }

QScrollBar:vertical { background: transparent; width: 8px; margin: 0; }
QScrollBar::handle:vertical { background: %line%; border-radius: 4px; min-height: 30px; }
QScrollBar::handle:vertical:hover { background: %accentDim%; }
QScrollBar::add-line, QScrollBar::sub-line { height: 0; width: 0; }
)")
    .replace("%bg%", c.bg).replace("%side%", c.side)
    .replace("%surface%", c.surface).replace("%surfaceHi%", c.surfaceHi)
    .replace("%line%", c.line).replace("%text%", c.text).replace("%dim%", c.dim)
    .replace("%accent%", c.accent).replace("%accentDim%", c.accentDim)
    .replace("%ok%", c.ok).replace("%err%", c.err).replace("%glow%", c.glowOk);
    return t;
}

// 读取持久化的主题选择（默认深色）
inline bool isDark()
{
    QSettings s;
    return s.value(QStringLiteral("ui/dark"), true).toBool();
}
inline void setDark(bool d) { QSettings s; s.setValue(QStringLiteral("ui/dark"), d); }

inline void apply(QApplication &app, bool darkTheme)
{
    app.setStyle(QStyleFactory::create(QStringLiteral("Fusion")));
    const C c = darkTheme ? dark() : light();
    QPalette pal;
    pal.setColor(QPalette::Window, QColor(c.bg));
    pal.setColor(QPalette::WindowText, QColor(c.text));
    pal.setColor(QPalette::Base, QColor(c.surface));
    pal.setColor(QPalette::Text, QColor(c.text));
    pal.setColor(QPalette::Button, QColor(c.surface));
    pal.setColor(QPalette::ButtonText, QColor(c.text));
    pal.setColor(QPalette::Highlight, QColor(c.accentDim));
    pal.setColor(QPalette::HighlightedText, QColor(c.text));
    app.setPalette(pal);
    app.setStyleSheet(qss(c));
}
} // namespace Theme
