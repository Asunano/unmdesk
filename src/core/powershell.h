#pragma once

#include <QByteArray>
#include <QString>

// Windows 提权脚本构造辅助（纯字符串处理，便于单元测试）。
namespace PowerShell
{
// PowerShell 单引号字符串字面量：内部的 ' 写成 ''
inline QString singleQuote(const QString &value)
{
    QString escaped = value;
    escaped.replace(QLatin1Char('\''), QStringLiteral("''"));
    return escaped;
}

// powershell.exe -EncodedCommand 要求 Base64(UTF-16LE)。
// 这里按 UTF-16 原始字节编码（仅用于 Windows x64 小端）。
inline QString encodeCommand(const QString &script)
{
    const QByteArray utf16(reinterpret_cast<const char *>(script.utf16()), script.size() * 2);
    return QString::fromLatin1(utf16.toBase64());
}
} // namespace PowerShell
