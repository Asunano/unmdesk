#include "gui/mainwindow.h"

#include <QApplication>
#include <QCheckBox>
#include <QCloseEvent>
#include <QClipboard>
#include <QDateTime>
#include <QFileInfo>
#include <QFontDatabase>
#include <QGuiApplication>
#include <QMenu>
#include <QHBoxLayout>
#include <QLineEdit>
#include <QMessageBox>
#include <QProcess>
#include <QSettings>
#include <QSpinBox>
#include <QStyle>
#include <QVBoxLayout>

#include "gui/autostart.h"
#include "gui/icons.h"
#include "gui/theme.h"

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
{
    QSettings s;
    m_cfg.load(&s);
    m_mgr.setConfig(m_cfg);

    auto *root = new QWidget(this);
    auto *lay = new QHBoxLayout(root);
    lay->setContentsMargins(0, 0, 0, 0);
    lay->setSpacing(0);
    lay->addWidget(buildSide());

    m_stack = new QStackedWidget(this);
    m_stack->addWidget(buildStatusPage()); // 0
    m_stack->addWidget(buildLogPage());    // 1
    m_stack->addWidget(buildConfigPage()); // 2
    lay->addWidget(m_stack, 1);
    setCentralWidget(root);
    resize(860, 600);

    connect(&m_mgr, &ServerManager::log, this, &MainWindow::onLog);
    connect(&m_mgr, &ServerManager::stateChanged, this, &MainWindow::onStateChanged);
    m_tick.setInterval(1000);
    connect(&m_tick, &QTimer::timeout, this, &MainWindow::onTick);

    updateStatusUI(false);
    buildTray();
    m_mgr.start(); // 启动即自动拉起 server
    m_tick.start();
}

void MainWindow::buildTray()
{
    auto *menu = new QMenu(this);
    menu->addAction(tr("打开主界面"), this, &QWidget::showNormal);
    menu->addAction(tr("退出"), qApp, [this]() {
        m_quitting = true;
        close();
        qApp->quit();
    });
    m_tray = new QSystemTrayIcon(Icons::appIcon(), this);
    m_tray->setContextMenu(menu);
    m_tray->setToolTip(QStringLiteral("UNMDesk"));
    connect(m_tray, &QSystemTrayIcon::activated, this, [this](QSystemTrayIcon::ActivationReason r) {
        if (r == QSystemTrayIcon::Trigger || r == QSystemTrayIcon::DoubleClick)
            showNormal();
    });
    m_tray->show();
}

MainWindow::~MainWindow()
{
    m_mgr.stop();
}

/* ---------- 侧栏 ---------- */
QWidget *MainWindow::buildSide()
{
    auto *side = new QWidget(this);
    side->setObjectName(QStringLiteral("side"));
    side->setFixedWidth(190);
    auto *lay = new QVBoxLayout(side);
    lay->setContentsMargins(10, 16, 10, 12);
    lay->setSpacing(4);

    auto *brand = new QHBoxLayout;
    auto *logo = new QLabel(this);
    logo->setPixmap(Icons::appPixmap(30));
    auto *name = new QLabel(QStringLiteral("UNMDesk"), this);
    name->setObjectName(QStringLiteral("brand"));
    brand->addWidget(logo);
    brand->addWidget(name);
    brand->addStretch(1);
    lay->addLayout(brand);
    lay->addSpacing(12);

    m_navState = new QPushButton(tr("◉  状态"), this);
    m_navLog = new QPushButton(tr("≡  日志"), this);
    m_navCfg = new QPushButton(tr("⚙  配置"), this);
    for (auto *b : {m_navState, m_navLog, m_navCfg}) {
        b->setObjectName(QStringLiteral("nav"));
        b->setCheckable(true);
        b->setCursor(Qt::PointingHandCursor);
        lay->addWidget(b);
    }
    m_navState->setChecked(true);
    connect(m_navState, &QPushButton::clicked, this, [this]() { switchPage(0); });
    connect(m_navLog, &QPushButton::clicked, this, [this]() { switchPage(1); });
    connect(m_navCfg, &QPushButton::clicked, this, [this]() { switchPage(2); });

    lay->addStretch(1);
    m_themeBtn = new QPushButton(this);
    m_themeBtn->setObjectName(QStringLiteral("themeBtn"));
    m_themeBtn->setCursor(Qt::PointingHandCursor);
    connect(m_themeBtn, &QPushButton::clicked, this, &MainWindow::onToggleTheme);
    lay->addWidget(m_themeBtn);
    refreshTheme();

    auto *foot = new QLabel(QStringLiteral("v" UNMDESK_VERSION " · server v0.29.0"), this);
    foot->setObjectName(QStringLiteral("foot"));
    lay->addWidget(foot);
    return side;
}

void MainWindow::refreshTheme()
{
    m_themeBtn->setText(Theme::isDark() ? tr("切换到浅色主题 ☀") : tr("切换到深色主题 ☾"));
}

void MainWindow::onToggleTheme()
{
    Theme::setDark(!Theme::isDark());
    Theme::apply(*qApp, Theme::isDark());
    refreshTheme();
    updateStatusUI(m_mgr.running()); // 状态徽章/电源键颜色随主题刷新
}

void MainWindow::switchPage(int idx)
{
    m_stack->setCurrentIndex(idx);
    m_navState->setChecked(idx == 0);
    m_navLog->setChecked(idx == 1);
    m_navCfg->setChecked(idx == 2);
}

/* ---------- 状态页 ---------- */
QWidget *MainWindow::buildStatusPage()
{
    auto *page = new QWidget(this);
    auto *lay = new QVBoxLayout(page);
    lay->setAlignment(Qt::AlignCenter);
    lay->setSpacing(8);

    m_badge = new QLabel(QStringLiteral("SERVER RUNNING"), this);
    m_badge->setObjectName(QStringLiteral("badge"));
    m_badge->setAlignment(Qt::AlignCenter);

    auto *title = new QLabel(tr("在网易云客户端中设置代理为"), this);
    title->setObjectName(QStringLiteral("heroTitle"));
    title->setAlignment(Qt::AlignCenter);

    m_addr = new QLabel(QStringLiteral("%1:%2").arg(m_cfg.host).arg(m_cfg.port), this);
    m_addr->setObjectName(QStringLiteral("addr"));
    m_addr->setAlignment(Qt::AlignCenter);
    m_addr->setCursor(Qt::PointingHandCursor);
    m_addr->setToolTip(tr("点击复制"));
    connect(m_addr, &QLabel::linkActivated, this, []() {});
    m_addr->installEventFilter(this);

    m_sub = new QLabel(this);
    m_sub->setObjectName(QStringLiteral("sub"));
    m_sub->setAlignment(Qt::AlignCenter);

    m_power = new QPushButton(QStringLiteral("■"), this);
    m_power->setObjectName(QStringLiteral("power"));
    m_power->setFixedSize(88, 88);
    m_power->setCursor(Qt::PointingHandCursor);
    connect(m_power, &QPushButton::clicked, this, &MainWindow::onPower);

    lay->addStretch(1);
    lay->addWidget(m_badge, 0, Qt::AlignCenter);
    lay->addSpacing(18);
    lay->addWidget(title, 0, Qt::AlignCenter);
    lay->addWidget(m_addr, 0, Qt::AlignCenter);
    lay->addWidget(m_sub, 0, Qt::AlignCenter);
    lay->addSpacing(20);
    lay->addWidget(m_power, 0, Qt::AlignCenter);
    lay->addStretch(1);
    return page;
}

bool MainWindow::eventFilter(QObject *obj, QEvent *ev)
{
    if (obj == m_addr && ev->type() == QEvent::MouseButtonRelease) {
        QGuiApplication::clipboard()->setText(m_addr->text());
        const QString old = m_addr->text();
        m_addr->setText(tr("已复制 ✓"));
        QTimer::singleShot(900, this, [this, old]() {
            if (m_mgr.running()) m_addr->setText(old);
        });
        return true;
    }
    return QMainWindow::eventFilter(obj, ev);
}

void MainWindow::onPower()
{
    if (m_mgr.running()) {
        m_mgr.stop();
    } else {
        m_mgr.start();
    }
}

void MainWindow::onTick()
{
    if (!m_mgr.running()) {
        m_sub->setText(tr("server 未运行 · 音源 %1").arg(
            m_cfg.sources.isEmpty() ? QStringLiteral("上游默认") : m_cfg.sources));
        return;
    }
    const qint64 secs = QDateTime::currentSecsSinceEpoch() - m_mgr.startedAtSecs();
    const qint64 h = secs / 3600, m = (secs % 3600) / 60;
    m_sub->setText(tr("运行 %1 时 %2 分 · 音源 %3")
                       .arg(h)
                       .arg(m, 2, 10, QLatin1Char('0'))
                       .arg(m_cfg.sources.isEmpty() ? QStringLiteral("上游默认") : m_cfg.sources));
}

void MainWindow::updateStatusUI(bool running)
{
    // 动态属性选择器（#badge.off）在窗口显示前的 polish 阶段不会重算，
    // 直接用独立样式表最稳（评审截图验证过 off 态会残留绿色）。
    if (running) {
        m_badge->setText(QStringLiteral("SERVER RUNNING"));
        m_badge->setStyleSheet(QStringLiteral(
            "QLabel#badge { color: %1; background: rgba(123,216,143,0.08); border: 1px solid rgba(123,216,143,0.25); }")
            .arg(QLatin1String(Theme::isDark() ? "#7BD88F" : "#1B9A55")));
        m_power->setStyleSheet(QStringLiteral(
            "QPushButton#power { border: 2px solid %1; color: %1; background: rgba(123,216,143,0.1); }")
            .arg(QLatin1String(Theme::isDark() ? "#7BD88F" : "#1B9A55")));
        m_power->setText(QStringLiteral("■"));
        m_addr->setEnabled(true);
    } else {
        m_badge->setText(QStringLiteral("SERVER STOPPED"));
        m_badge->setStyleSheet(QStringLiteral(
            "QLabel#badge { color: %1; background: rgba(242,139,130,0.08); border: 1px solid rgba(242,139,130,0.3); }")
            .arg(QLatin1String(Theme::isDark() ? "#F28B82" : "#C74E42")));
        m_power->setStyleSheet(QStringLiteral(
            "QPushButton#power { border: 2px solid %1; color: %1; background: rgba(242,139,130,0.1); }")
            .arg(QLatin1String(Theme::isDark() ? "#F28B82" : "#C74E42")));
        m_power->setText(QStringLiteral("▶"));
        m_addr->setEnabled(false);
    }
}

/* ---------- 日志页 ---------- */
QWidget *MainWindow::buildLogPage()
{
    auto *page = new QWidget(this);
    auto *lay = new QVBoxLayout(page);
    lay->setContentsMargins(22, 22, 22, 22);
    lay->setSpacing(12);

    auto *hd = new QLabel(tr("实时日志 · 最近 2000 行 · 自动滚动"), this);
    hd->setObjectName(QStringLiteral("pageHd"));
    lay->addWidget(hd);

    m_log = new QPlainTextEdit(this);
    m_log->setObjectName(QStringLiteral("logView"));
    m_log->setReadOnly(true);
    m_log->setMaximumBlockCount(2000);
    lay->addWidget(m_log, 1);
    return page;
}

/* ---------- 配置页 ---------- */
QWidget *MainWindow::buildConfigPage()
{
    auto *page = new QWidget(this);
    auto *outer = new QVBoxLayout(page);
    outer->setContentsMargins(22, 22, 22, 22);
    outer->setSpacing(12);
    auto *hd = new QLabel(tr("配置 · 保存后自动重启 server 生效"), this);
    hd->setObjectName(QStringLiteral("pageHd"));
    outer->addWidget(hd);

    auto *card = new QWidget(this);
    card->setObjectName(QStringLiteral("formCard"));
    auto *lay = new QVBoxLayout(card);
    lay->setContentsMargins(22, 18, 22, 18);
    lay->setSpacing(14);

    auto mkLabel = [this](const QString &t) {
        auto *l = new QLabel(t, this);
        l->setObjectName(QStringLiteral("frow"));
        return l;
    };

    auto *sec1 = new QLabel(tr("服务器"), this);
    sec1->setObjectName(QStringLiteral("section"));
    lay->addWidget(sec1);

    auto addRow = [&](const QString &label, QWidget *w) {
        auto *row = new QHBoxLayout;
        row->addWidget(mkLabel(label));
        row->addWidget(w, 1);
        lay->addLayout(row);
    };

    m_host = new QLineEdit(m_cfg.host, this);
    addRow(tr("监听地址"), m_host);
    m_port = new QSpinBox(this);
    m_port->setRange(1, 65535);
    m_port->setValue(m_cfg.port);
    addRow(tr("HTTP 端口"), m_port);
    m_httpsPort = new QSpinBox(this);
    m_httpsPort->setRange(0, 65535);
    m_httpsPort->setValue(m_cfg.httpsPort);
    m_httpsPort->setSpecialValueText(tr("留空不启用"));
    addRow(tr("HTTPS 端口"), m_httpsPort);
    m_sources = new QLineEdit(m_cfg.sources, this);
    m_sources->setPlaceholderText(tr("留空 = 上游默认 (kugou bodian migu ytdlp)"));
    m_sources->setToolTip(tr("可选: qq kugou kuwo bodian migu joox youtube youtubedl ytdlp bilibili bilivideo pyncmd"));
    addRow(tr("音源"), m_sources);
    m_strict = new QCheckBox(tr("严格模式（仅拦截网易云域名）"), this);
    m_strict->setChecked(m_cfg.strict);
    lay->addWidget(m_strict);

    auto *sec2 = new QLabel(tr("系统"), this);
    sec2->setObjectName(QStringLiteral("section"));
    lay->addWidget(sec2);
    m_autostart = new QCheckBox(tr("开机自启"), this);
    m_autostart->setChecked(AutoStart::enabled());
    lay->addWidget(m_autostart);
    m_cert = new QCheckBox(tr("安装 CA 证书（HTTPS 拦截需要，需管理员权限）"), this);
    connect(m_cert, &QCheckBox::clicked, this, &MainWindow::onInstallCert);
    lay->addWidget(m_cert);

    lay->addStretch(1);
    auto *btns = new QHBoxLayout;
    btns->addStretch(1);
    auto *restore = new QPushButton(tr("恢复默认"), this);
    restore->setObjectName(QStringLiteral("sbtn"));
    auto *save = new QPushButton(tr("保存并重启 server"), this);
    save->setObjectName(QStringLiteral("saveBtn"));
    connect(restore, &QPushButton::clicked, this, &MainWindow::onRestoreDefaults);
    connect(save, &QPushButton::clicked, this, &MainWindow::onSaveConfig);
    btns->addWidget(restore);
    btns->addWidget(save);
    lay->addLayout(btns);

    outer->addWidget(card, 1);
    return page;
}

void MainWindow::onSaveConfig()
{
    m_cfg.host = m_host->text().trimmed();
    if (m_cfg.host.isEmpty())
        m_cfg.host = QStringLiteral("127.0.0.1");
    m_cfg.port = quint16(m_port->value());
    m_cfg.httpsPort = quint16(m_httpsPort->value());
    m_cfg.sources = m_sources->text().trimmed();
    m_cfg.strict = m_strict->isChecked();

    QSettings s;
    m_cfg.save(&s);
    AutoStart::setEnabled(m_autostart->isChecked());
    m_mgr.setConfig(m_cfg);
    m_mgr.restart();
    onLog(tr("配置已保存并应用"));
}

void MainWindow::onRestoreDefaults()
{
    m_cfg = ServerConfig{}; // 回到默认值（音源留空 = 上游默认）
    QSettings s;
    m_cfg.save(&s);
    m_host->setText(m_cfg.host);
    m_port->setValue(m_cfg.port);
    m_httpsPort->setValue(m_cfg.httpsPort);
    m_sources->setText(m_cfg.sources);
    m_strict->setChecked(m_cfg.strict);
    m_mgr.setConfig(m_cfg);
    m_mgr.restart();
    onLog(tr("已恢复默认配置并应用"));
}

/* ---------- CA 证书 ---------- */
QString MainWindow::findCaCert() const
{
    const QDir appDir(QCoreApplication::applicationDirPath());
    for (const QString &p : {appDir.filePath(QStringLiteral("ca.crt")),
                             appDir.filePath(QStringLiteral("server/ca.crt")),
                             appDir.filePath(QStringLiteral("unblock-server/ca.crt"))})
        if (QFileInfo::exists(p))
            return p;
    return QString();
}

void MainWindow::onInstallCert(bool checked)
{
    if (!checked) {
        onLog(tr("如需移除证书，请在系统信任库中手动删除 UnblockNeteaseMusic CA"));
        return;
    }

    // ca.crt 由 server 在启用 HTTPS 后生成。未启用则自动开启 23333 并热重启，
    // 轮询等待证书落盘后再继续提权安装（参考上游 discussion #426）。
    const QString cert = findCaCert();
    if (cert.isEmpty()) {
        if (m_cfg.httpsPort == 0) {
            m_cfg.httpsPort = 23333;
            m_httpsPort->setValue(23333);
            QSettings s;
            m_cfg.save(&s);
            m_mgr.setConfig(m_cfg);
            m_mgr.restart();
            onLog(tr("ca.crt 需 HTTPS 模式：已自动启用 HTTPS 端口 23333 并重启 server，等待证书生成…"));
            m_certTries = 0;
            if (!m_certPoll) {
                m_certPoll = new QTimer(this);
                m_certPoll->setInterval(2000);
                connect(m_certPoll, &QTimer::timeout, this, [this]() {
                    const QString c = findCaCert();
                    if (!c.isEmpty()) {
                        m_certPoll->stop();
                        onLog(tr("ca.crt 已生成，开始安装"));
                        m_cert->setChecked(true);
                        onInstallCert(true);
                    } else if (++m_certTries > 5) {
                        m_certPoll->stop();
                        m_cert->setChecked(false);
                        onLog(tr("等待 ca.crt 超时（10s）：检查 23333 端口是否被占用，或 server 是否正常启动"));
                    }
                });
            }
            m_certPoll->start();
        } else {
            onLog(tr("未找到 ca.crt：证书文件需与程序同目录（完整安装包自带）。请解压完整包，或从上游仓库获取 ca.crt 放到程序目录"));
            m_cert->setChecked(false);
        }
        return;
    }
    installCertNow(cert);
}

void MainWindow::installCertNow(const QString &cert)
{
#ifdef Q_OS_WIN
    // certutil 需要管理员权限：非提权 powershell 里用 Start-Process -Verb RunAs
    // 拉起提权 powershell；内层脚本走 EncodedCommand 避开嵌套引号问题。
    // 提权窗口内打印结果并等待按键（否则黑框一闪而过，成败都看不见）。
    const QString inner = QStringLiteral(
        "certutil -addstore -f root '%1'; "
        "Write-Host ''; "
        "if ($LASTEXITCODE -eq 0) { Write-Host '== 证书安装成功 ==' -ForegroundColor Green } "
        "else { Write-Host '== 证书安装失败，请截图反馈 ==' -ForegroundColor Red }; "
        "Write-Host ''; "
        "Read-Host '按回车键关闭窗口' | Out-Null").arg(cert);
    const QByteArray b64 = QString::fromUtf16(
                               reinterpret_cast<const char16_t *>(inner.utf16()), inner.size())
                               .toUtf8()
                               .toBase64();
    const QString outer = QStringLiteral(
        "Start-Process powershell -Verb RunAs -ArgumentList '-NoProfile','-EncodedCommand','%1'")
        .arg(QString::fromLatin1(b64));
    const bool ok = QProcess::startDetached(QStringLiteral("powershell"),
                                            {QStringLiteral("-NoProfile"), QStringLiteral("-Command"), outer});
    if (ok) {
        onLog(tr("已弹出 UAC 提权窗口，请确认；结果窗口会显示安装成败"));
        // 4 秒后从证书库侧面验证（验证不需要提权）
        QTimer::singleShot(4000, this, [this]() {
            QProcess p;
            p.start(QStringLiteral("certutil"),
                    {QStringLiteral("-verifystore"), QStringLiteral("Root"),
                     QStringLiteral("UnblockNeteaseMusic")});
            if (!p.waitForFinished(5000))
                return;
            const QString out = QString::fromLocal8Bit(p.readAllStandardOutput());
            if (out.contains(QStringLiteral("dwErrorStatus=0"), Qt::CaseInsensitive)) {
                onLog(tr("证书已确认写入系统信任库（Root）"));
                m_cert->setChecked(true);
            } else {
                onLog(tr("证书库中未查到 UnblockNeteaseMusic CA：UAC 被取消或安装失败，请重试"));
                m_cert->setChecked(false);
            }
        });
    } else {
        onLog(tr("无法启动提权安装程序"));
        m_cert->setChecked(false);
    }
#else
    const bool ok = QProcess::startDetached(QStringLiteral("pkexec"),
                                            {QStringLiteral("cp"), cert,
                                             QStringLiteral("/usr/local/share/ca-certificates/unmdesk.crt")});
    onLog(ok ? tr("已请求授权复制证书，之后请运行 update-ca-certificates")
             : tr("无法启动授权程序（pkexec 不可用）"));
#endif
}

/* ---------- 日志与状态 ---------- */
void MainWindow::onLog(const QString &line)
{
    m_log->appendPlainText(line);
    qInfo("%s", qUtf8Printable(line));
}

void MainWindow::onStateChanged(bool running)
{
    updateStatusUI(running);
    if (running)
        m_addr->setText(QStringLiteral("%1:%2").arg(m_cfg.host).arg(m_cfg.port));
}

void MainWindow::closeEvent(QCloseEvent *e)
{
    if (!m_quitting && QSystemTrayIcon::isSystemTrayAvailable()) {
        hide(); // 关窗缩托盘，server 继续跑
        e->ignore();
        return;
    }
    m_mgr.stop();
    e->accept();
}
