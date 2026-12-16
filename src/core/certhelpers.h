#pragma once

#include <QCryptographicHash>
#include <QList>
#include <QSslCertificate>
#include <QString>

// 证书辅助函数（纯本地解析，不访问系统证书库）。
namespace CertHelpers
{
// 返回 PEM 文件中首张证书的 SHA-1 指纹：大写十六进制、无分隔符，可直接传给 certutil。
// 注意：QSslCertificate::digest() 返回的是原始二进制摘要，必须 toHex() 才能作为字符串使用。
// 文件缺失、格式错误或证书无效时返回空串。
inline QString sha1Fingerprint(const QString &certPath)
{
    if (certPath.isEmpty())
        return QString();
    const QList<QSslCertificate> certs = QSslCertificate::fromPath(certPath, QSsl::Pem);
    if (certs.isEmpty() || certs.first().isNull())
        return QString();
    return QString::fromLatin1(certs.first().digest(QCryptographicHash::Sha1).toHex()).toUpper();
}
} // namespace CertHelpers
