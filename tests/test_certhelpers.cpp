#include <QtTest/QtTest>

#include <QFile>
#include <QTemporaryDir>

#include "core/certhelpers.h"

class CertHelpersTest : public QObject
{
    Q_OBJECT
private slots:
    void knownCertificateFingerprint();
    void invalidInputsReturnEmpty();
};

void CertHelpersTest::knownCertificateFingerprint()
{
    // 上游 v0.29.0 的 ca.crt：SHA-1 指纹应与 Windows 证书库 Thumbprint 完全一致
    const QString fingerprint = CertHelpers::sha1Fingerprint(QString::fromUtf8(UNMDESK_TEST_CERT_FILE));
    QCOMPARE(fingerprint, QStringLiteral("7D3EA9D87EA2F2600FCCE237AA8989B8805549DC"));
}

void CertHelpersTest::invalidInputsReturnEmpty()
{
    QVERIFY(CertHelpers::sha1Fingerprint(QString()).isEmpty());
    QVERIFY(CertHelpers::sha1Fingerprint(QStringLiteral("Z:/definitely/not/exist/ca.crt")).isEmpty());

    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString bad = dir.filePath(QStringLiteral("bad.crt"));
    QFile f(bad);
    QVERIFY(f.open(QIODevice::WriteOnly));
    f.write("not a certificate\n");
    f.close();
    QVERIFY(CertHelpers::sha1Fingerprint(bad).isEmpty());
}

QTEST_GUILESS_MAIN(CertHelpersTest)
#include "test_certhelpers.moc"
