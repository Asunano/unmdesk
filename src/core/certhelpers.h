#pragma once

#include <QCryptographicHash>
#include <QDateTime>
#include <QList>
#include <QSslCertificate>
#include <QString>

// 证书辅助函数（纯本地解析，不访问系统证书库）。
namespace CertHelpers
{
struct CertificateInfo
{
    bool ok = false;
    QString fingerprint; // 大写十六进制、无分隔符
    QDateTime notBefore;
    QDateTime notAfter;
};

// 读取 PEM 文件中首张证书的指纹与有效期；失败时 ok == false
inline CertificateInfo readCertificate(const QString &certPath)
{
    CertificateInfo info;
    if (certPath.isEmpty())
        return info;
    const QList<QSslCertificate> certs = QSslCertificate::fromPath(certPath, QSsl::Pem);
    if (certs.isEmpty() || certs.first().isNull())
        return info;
    const QSslCertificate &cert = certs.first();
    info.ok = true;
    info.fingerprint = QString::fromLatin1(cert.digest(QCryptographicHash::Sha1).toHex()).toUpper();
    info.notBefore = cert.effectiveDate();
    info.notAfter = cert.expiryDate();
    return info;
}

// 返回 PEM 文件中首张证书的 SHA-1 指纹：大写十六进制、无分隔符，可直接传给 certutil。
// 注意：QSslCertificate::digest() 返回的是原始二进制摘要，必须 toHex() 才能作为字符串使用。
// 文件缺失、格式错误或证书无效时返回空串。
inline QString sha1Fingerprint(const QString &certPath)
{
    return readCertificate(certPath).fingerprint;
}
} // namespace CertHelpers
