#pragma once

#include <QCheckBox>
#include <QColor>
#include <QEnterEvent>
#include <QFontMetrics>
#include <QPainter>
#include <QSizePolicy>

// 自绘开关：轨道 + 滑块 + 文本。保留 QCheckBox 的点击/键盘/无障碍行为，
// 选中状态同时通过滑块位置和颜色区分，不依赖外部图片资源，随主题调色板重绘。
class ToggleSwitch : public QCheckBox
{
public:
    explicit ToggleSwitch(const QString &text, QWidget *parent = nullptr)
        : QCheckBox(text, parent)
    {
        setCursor(Qt::PointingHandCursor);
        setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    }

    QSize sizeHint() const override
    {
        const QFontMetrics fm(font());
        const int textWidth = text().isEmpty() ? 0 : kGap + fm.horizontalAdvance(text());
        return QSize(kTrackW + textWidth, qMax(kTrackH, fm.height()) + 2);
    }

    QSize minimumSizeHint() const override { return sizeHint(); }

protected:
    void enterEvent(QEnterEvent *event) override
    {
        QCheckBox::enterEvent(event);
        update();
    }

    void leaveEvent(QEvent *event) override
    {
        QCheckBox::leaveEvent(event);
        update();
    }

    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing, true);

        const bool on = isChecked();
        const bool en = isEnabled();
        QColor accent = palette().color(QPalette::Link);
        QColor track = on ? accent : palette().color(QPalette::Mid);
        if (en && underMouse())
            track = on ? track.lighter(112) : track.lighter(118);
        if (!en) {
            accent.setAlpha(110);
            track.setAlpha(110);
        }

        const QRectF trackRect(0.0, (height() - kTrackH) / 2.0, kTrackW, kTrackH);
        p.setPen(Qt::NoPen);
        p.setBrush(track);
        p.drawRoundedRect(trackRect, kTrackH / 2.0, kTrackH / 2.0);

        const qreal knob = kTrackH - 4.0;
        const qreal knobX = on ? trackRect.right() - 2.0 - knob : trackRect.left() + 2.0;
        p.setBrush(en ? QColor(Qt::white) : QColor(255, 255, 255, 160));
        p.drawEllipse(QRectF(knobX, trackRect.top() + 2.0, knob, knob));

        if (!text().isEmpty()) {
            const QColor textColor = palette().color(en ? QPalette::Active : QPalette::Disabled,
                                                      QPalette::WindowText);
            p.setPen(textColor);
            const QRectF textRect(kTrackW + kGap, 0, width() - kTrackW - kGap, height());
            p.drawText(textRect, int(Qt::AlignVCenter | Qt::AlignLeft), text());
        }

        if (hasFocus()) {
            p.setBrush(Qt::NoBrush);
            p.setPen(QPen(accent, 1.0, Qt::DotLine));
            p.drawRoundedRect(QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5), 4.0, 4.0);
        }
    }

private:
    static constexpr int kTrackW = 40;
    static constexpr int kTrackH = 22;
    static constexpr int kGap = 10;
};
