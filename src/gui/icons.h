#pragma once

#include <QIcon>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>

// 程序图标：圆角方块 + 音符斜杠（“解锁”意象），代码自绘，无外部资源依赖。
namespace Icons
{
inline QPixmap appPixmap(int size)
{
    QPixmap pm(size, size);
    pm.fill(Qt::transparent);
    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing);

    const qreal r = size * 0.24;
    QPainterPath bg;
    bg.addRoundedRect(0, 0, size, size, r, r);
    p.fillPath(bg, QColor(0x67, 0x50, 0xA4)); // M3 primary

    // 音符：符头 + 符干 + 旗
    p.setPen(QPen(QColor(0xE8, 0xDE, 0xFF), size * 0.07, Qt::SolidLine, Qt::RoundCap));
    const qreal stemX = size * 0.58, headY = size * 0.62;
    p.drawLine(QPointF(stemX, size * 0.22), QPointF(stemX, headY));
    // 符头（椭圆）
    QPainterPath head;
    head.addEllipse(QPointF(stemX - size * 0.14, headY), size * 0.14, size * 0.10);
    p.fillPath(head, QColor(0xE8, 0xDE, 0xFF));
    // 符旗（贝塞尔）
    QPainterPath flag;
    flag.moveTo(stemX, size * 0.22);
    flag.quadTo(stemX + size * 0.16, size * 0.28, stemX + size * 0.05, size * 0.42);
    p.strokePath(flag, p.pen());

    // 斜杠（“解锁”）
    p.setPen(QPen(QColor(0xFF, 0xD8, 0xE4), size * 0.09, Qt::SolidLine, Qt::RoundCap));
    p.drawLine(QPointF(size * 0.2, size * 0.8), QPointF(size * 0.8, size * 0.2));
    return pm;
}

inline QIcon appIcon()
{
    QIcon ic;
    for (int s : {16, 24, 32, 48, 64, 128, 256})
        ic.addPixmap(appPixmap(s));
    return ic;
}
} // namespace Icons
