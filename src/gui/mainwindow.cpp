#include "gui/mainwindow.h"

#include <QApplication>
#include <QCheckBox>
#include <QCloseEvent>
#include <QClipboard>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QMouseEvent>
#include <QSettings>
#include <QSpinBox>
#include <QStandardPaths>
#include <QVBoxLayout>

#include "core/certhelpers.h"
#include "core/powershell.h"
#include "gui/autostart.h"
#include "gui/icons.h"
#include "gui/theme.h"
#include "gui/toggleswitch.h"

namespace
{
constexpr auto kCertSubjectCn = "UnblockNeteaseMusic Root CA";
constexpr auto kLinuxCertPath = "/usr/local/share/ca-certificates/unmdesk.crt";
constexpr int kCertPollIntervalMs = 1000;
constexpr int kCertPollMaxTries = 20;

#ifdef Q_OS_WIN
QString systemToolPath(const QString &exe)
{
    const QString root = qEnvironmentVariable("SystemRoot", QStringLiteral("C:\\Windows"));
    const QString path = QDir(root).filePath(QStringLiteral("System32/") + exe);
    return QFileInfo::exists(path) ? QDir::toNativeSeparators(path) : exe;
}

// 构造“外层非提权 PowerShell 启动内层提权 PowerShell”的参数。
// 内层脚本一律 EncodedCommand（UTF-16LE Base64），彻底避开引号嵌套问题。
QStringList windowsElevationArgs(const QString &innerScript)
{
    const QString ps = systemToolPath(QStringLiteral("powershell.exe"));
    const QString innerB64 = PowerShell::encodeCommand(innerScript);
    const QString outer = QStringLiteral(
        "$ErrorActionPreference='Stop'; $code=1; "
        "try { $p = Start-Process -FilePath '%1' -Verb RunAs -PassThru -Wait "
        "-ArgumentList '-NoProfile','-NonInteractive','-WindowStyle','Hidden','-EncodedCommand','%2'; "
        "$code = $p.ExitCode } catch { $code = 1223 }; exit $code")
        .arg(PowerShell::singleQuote(ps), innerB64);
    return { QStringLiteral("-NoProfile"), QStringLiteral("-NonInteractive"),
             QStringLiteral("-EncodedCommand"), PowerShell::encodeCommand(outer) };
}
#endif

} // namespace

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

    updateStatusUI(ServerManager::State::Stopped);
    updateSubText(ServerManager::State::Stopped);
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

    // 版本号统一来源：CMake 从 SERVER_VERSION 注入 UNMDESK_SERVER_VERSION
    auto *foot = new QLabel(QStringLiteral("v" UNMDESK_VERSION " · server " UNMDESK_SERVER_VERSION), this);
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
    updateStatusUI(m_mgr.state()); // 状态徽章/电源键颜色随主题刷新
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

    m_badge = new QLabel(QStringLiteral("SERVER STOPPED"), this);
    m_badge->setObjectName(QStringLiteral("badge"));
    m_badge->setAlignment(Qt::AlignCenter);

    auto *title = new QLabel(tr("在网易云客户端中设置代理为"), this);
    title->setObjectName(QStringLiteral("heroTitle"));
    title->setAlignment(Qt::AlignCenter);

    m_addr = new QLabel(proxyAddress(), this);
    m_addr->setObjectName(QStringLiteral("addr"));
    m_addr->setAlignment(Qt::AlignCenter);
    m_addr->setCursor(Qt::PointingHandCursor);
    m_addr->setToolTip(tr("点击复制"));
    m_addr->installEventFilter(this);

    m_sub = new QLabel(this);
    m_sub->setObjectName(QStringLiteral("sub"));
    m_sub->setAlignment(Qt::AlignCenter);

    m_power = new QPushButton(QStringLiteral("▶"), this);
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

QString MainWindow::proxyAddress() const
{
    QString host = m_cfg.host.trimmed();
    if (host.isEmpty() || ServerConfig::isWildcardHostName(host))
        host = QStringLiteral("127.0.0.1");
    if (host.contains(QLatin1Char(':')) && !host.startsWith(QLatin1Char('[')))
        host = QStringLiteral("[") + host + QStringLiteral("]");
    return QStringLiteral("%1:%2").arg(host).arg(m_cfg.port);
}

QString MainWindow::sourcesLabel() const
{
    const QStringList src = m_cfg.parsedSources();
    return src.isEmpty() ? tr("上游默认") : src.join(QLatin1Char(' '));
}

void MainWindow::updateAddressDisplay()
{
    if (!m_addr)
        return;
    m_addr->setText(m_addrCopied ? tr("已复制 ✓") : proxyAddress());
}

bool MainWindow::eventFilter(QObject *obj, QEvent *ev)
{
    if (obj == m_addr && ev->type() == QEvent::MouseButtonRelease) {
        const auto *me = static_cast<QMouseEvent *>(ev);
        if (me->button() != Qt::LeftButton)
            return QMainWindow::eventFilter(obj, ev);
        if (!m_mgr.running())
            return true;
        QGuiApplication::clipboard()->setText(proxyAddress());
        m_addrCopied = true;
        const int seq = ++m_addrCopySeq;
        updateAddressDisplay();
        QTimer::singleShot(900, this, [this, seq]() {
            if (seq != m_addrCopySeq)
                return;
            m_addrCopied = false;
            updateAddressDisplay();
        });
        return true;
    }
    return QMainWindow::eventFilter(obj, ev);
}

void MainWindow::onPower()
{
    switch (m_mgr.state()) {
    case ServerManager::State::Stopped:
        m_mgr.start();
        break;
    case ServerManager::State::Starting:
    case ServerManager::State::Running:
        m_mgr.stop();
        break;
    case ServerManager::State::Stopping:
        break; // 停止中按钮已禁用
    }
}

void MainWindow::onTick()
{
    updateSubText(m_mgr.state());
}

void MainWindow::updateStatusUI(ServerManager::State state)
{
    using State = ServerManager::State;
    const Theme::C c = Theme::isDark() ? Theme::dark() : Theme::light();
    const QString ok = QString::fromLatin1(c.ok);
    const QString err = QString::fromLatin1(c.err);
    const QString warn = QString::fromLatin1(c.warn);

    const bool active = (state == State::Running || state == State::Starting);
    QString badgeText, color, badgeBg, badgeBorder, powerText, powerBg, powerHover;
    bool powerEnabled = true;

    switch (state) {
    case State::Running:
    case State::Starting:
        badgeText = state == State::Running ? QStringLiteral("SERVER RUNNING") : QStringLiteral("SERVER STARTING");
        color = ok;
        badgeBg = QStringLiteral("rgba(123,216,143,0.08)");
        badgeBorder = QStringLiteral("rgba(123,216,143,0.25)");
        powerText = QStringLiteral("■");
        powerBg = QStringLiteral("rgba(123,216,143,0.1)");
        powerHover = QStringLiteral("rgba(123,216,143,0.22)");
        break;
    case State::Stopping:
        badgeText = QStringLiteral("SERVER STOPPING");
        color = warn;
        badgeBg = QStringLiteral("rgba(245,196,107,0.08)");
        badgeBorder = QStringLiteral("rgba(245,196,107,0.3)");
        powerText = QStringLiteral("…");
        powerBg = QStringLiteral("rgba(245,196,107,0.08)");
        powerHover = powerBg;
        powerEnabled = false;
        break;
    case State::Stopped:
        badgeText = QStringLiteral("SERVER STOPPED");
        color = err;
        badgeBg = QStringLiteral("rgba(242,139,130,0.08)");
        badgeBorder = QStringLiteral("rgba(242,139,130,0.3)");
        powerText = QStringLiteral("▶");
        powerBg = QStringLiteral("rgba(242,139,130,0.1)");
        powerHover = QStringLiteral("rgba(242,139,130,0.2)");
        break;
    }

    m_badge->setText(badgeText);
    m_badge->setStyleSheet(QStringLiteral(
        "QLabel#badge { color: %1; background: %2; border: 1px solid %3; }")
        .arg(color, badgeBg, badgeBorder));

    m_power->setText(powerText);
    m_power->setEnabled(powerEnabled);
    QString ps = QStringLiteral(
        "QPushButton#power { border: 2px solid %1; color: %1; background: %2; } "
        "QPushButton#power:hover { background: %3; }").arg(color, powerBg, powerHover);
    if (!powerEnabled) {
        ps += QStringLiteral(" QPushButton#power:disabled { border: 2px solid %1; color: %1; background: %2; }")
                  .arg(color, powerBg);
    }
    m_power->setStyleSheet(ps);

    m_addr->setEnabled(active);
    updateAddressDisplay();
}

void MainWindow::updateSubText(ServerManager::State state)
{
    using State = ServerManager::State;
    const QString src = sourcesLabel();
    switch (state) {
    case State::Running: {
        const qint64 secs = qMax<qint64>(0, QDateTime::currentSecsSinceEpoch() - m_mgr.startedAtSecs());
        const qint64 h = secs / 3600, m = (secs % 3600) / 60;
        m_sub->setText(tr("运行 %1 时 %2 分 · 音源 %3")
                           .arg(h)
                           .arg(m, 2, 10, QLatin1Char('0'))
                           .arg(src));
        break;
    }
    case State::Starting:
        m_sub->setText(tr("正在启动 server… · 音源 %1").arg(src));
        break;
    case State::Stopping:
        m_sub->setText(tr("正在停止 server…"));
        break;
    case State::Stopped:
        m_sub->setText(tr("server 未运行 · 音源 %1").arg(src));
        break;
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
    auto *hd = new QLabel(tr("配置 · 保存后自动重启运行中的 server"), this);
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
    m_sources->setToolTip(tr("空格分隔，可选: qq kugou kuwo bodian migu joox youtube youtubedl ytdlp bilibili bilivideo pyncmd"));
    addRow(tr("音源"), m_sources);
    m_strict = new ToggleSwitch(tr("严格模式（仅拦截网易云域名）"), this);
    m_strict->setChecked(m_cfg.strict);
    lay->addWidget(m_strict);

    auto *sec2 = new QLabel(tr("系统"), this);
    sec2->setObjectName(QStringLiteral("section"));
    lay->addWidget(sec2);
    m_autostart = new ToggleSwitch(tr("开机自启"), this);
    m_autostart->setChecked(AutoStart::enabled());
    lay->addWidget(m_autostart);
    m_cert = new ToggleSwitch(tr("信任 CA 证书（HTTPS 拦截需要，写入系统根证书库）"), this);
    m_cert->setChecked(certificateInstalled());
    connect(m_cert, &QCheckBox::clicked, this, &MainWindow::onCertClicked);
    lay->addWidget(m_cert);

    lay->addStretch(1);
    auto *btns = new QHBoxLayout;
    btns->addStretch(1);
    auto *restore = new QPushButton(tr("恢复服务器默认"), this);
    restore->setObjectName(QStringLiteral("sbtn"));
    restore->setToolTip(tr("仅重置监听地址/端口/音源/严格模式；不影响开机自启与 CA 证书"));
    auto *save = new QPushButton(tr("保存并应用"), this);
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
    ServerConfig next = m_cfg;
    next.host = m_host->text().trimmed();
    if (next.host.isEmpty())
        next.host = QStringLiteral("127.0.0.1");
    next.port = quint16(m_port->value());
    next.httpsPort = quint16(m_httpsPort->value());
    next.sources = m_sources->text().trimmed();
    next.strict = m_strict->isChecked();

    const QString err = next.validate();
    if (!err.isEmpty()) {
        QMessageBox::warning(this, tr("配置无效"), err);
        return;
    }
    next.sources = next.normalizedSources();

    if (!next.isLoopbackHost()) {
        const auto answer = QMessageBox::warning(
            this, tr("确认监听地址"),
            tr("监听地址 %1 不是本机回环地址。\n\n"
               "UnblockNeteaseMusic server 没有身份验证，绑定到所有网卡或局域网地址后，"
               "同网络的其他设备也能把它当作代理使用。\n\n"
               "确定仍要使用该监听地址吗？")
                .arg(next.host),
            QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
        if (answer != QMessageBox::Yes)
            return;
    }

    QSettings s;
    next.save(&s);
    s.sync();
    if (s.status() != QSettings::NoError) {
        QMessageBox::critical(this, tr("保存失败"),
                              tr("无法写入配置文件（QSettings 状态 %1）").arg(int(s.status())));
        return;
    }

    QString autoErr;
    if (!AutoStart::setEnabled(m_autostart->isChecked(), &autoErr)) {
        onLog(tr("设置开机自启失败：%1").arg(autoErr));
        m_autostart->setChecked(AutoStart::enabled());
    }

    m_cfg = next;
    m_host->setText(m_cfg.host);
    m_sources->setText(m_cfg.sources);

    const bool wasActive = m_mgr.running();
    m_mgr.setConfig(m_cfg);
    if (wasActive) {
        m_mgr.restart();
        onLog(tr("配置已保存，正在重启 server…"));
    } else {
        updateStatusUI(m_mgr.state());
        updateSubText(m_mgr.state());
        onLog(tr("配置已保存（server 未运行；等待中的自动重启会使用新配置）"));
    }
}

void MainWindow::onRestoreDefaults()
{
    ServerConfig defaults;
    QSettings s;
    defaults.save(&s);
    s.sync();
    if (s.status() != QSettings::NoError) {
        QMessageBox::critical(this, tr("保存失败"),
                              tr("无法写入配置文件（QSettings 状态 %1）").arg(int(s.status())));
        return;
    }

    m_cfg = defaults; // 回到默认值（音源留空 = 上游默认）
    m_host->setText(m_cfg.host);
    m_port->setValue(m_cfg.port);
    m_httpsPort->setValue(m_cfg.httpsPort);
    m_sources->setText(m_cfg.sources);
    m_strict->setChecked(m_cfg.strict);
    m_mgr.setConfig(m_cfg);
    if (m_mgr.running()) {
        m_mgr.restart();
        onLog(tr("已恢复默认配置，正在重启 server…"));
    } else {
        updateStatusUI(m_mgr.state());
        updateSubText(m_mgr.state());
        onLog(tr("已恢复默认配置（server 未运行；等待中的自动重启会使用新配置）"));
    }
}

/* ---------- CA 证书 ---------- */
QString MainWindow::findCaCert() const
{
    const QDir appDir(QCoreApplication::applicationDirPath());
    const QString direct = appDir.filePath(QStringLiteral("ca.crt"));
    if (QFileInfo::exists(direct))
        return direct;
    for (const QString &pattern : { QStringLiteral("unblock*"), QStringLiteral("server*") }) {
        const QFileInfoList dirs = appDir.entryInfoList(QStringList { pattern },
                                                        QDir::Dirs | QDir::NoDotAndDotDot);
        for (const QFileInfo &entry : dirs) {
            const QString p = QDir(entry.absoluteFilePath()).filePath(QStringLiteral("ca.crt"));
            if (QFileInfo::exists(p))
                return p;
        }
    }
    return QString();
}

bool MainWindow::certificateInstalled() const
{
#ifdef Q_OS_WIN
    const QString fingerprint = CertHelpers::sha1Fingerprint(findCaCert());
    const QString id = fingerprint.isEmpty() ? QString::fromLatin1(kCertSubjectCn) : fingerprint;
    const QString certutil = systemToolPath(QStringLiteral("certutil.exe"));
    const auto inStore = [&](bool currentUser) {
        QProcess p;
        QStringList args;
        if (currentUser)
            args << QStringLiteral("-user");
        args << QStringLiteral("-verifystore") << QStringLiteral("Root") << id;
        p.start(certutil, args);
        if (!p.waitForFinished(5000)) {
            p.kill();
            p.waitForFinished(1000);
            return false;
        }
        return p.exitStatus() == QProcess::NormalExit && p.exitCode() == 0;
    };
    // 本程序安装到本机 Root，但用户可能手工导入过当前用户 Root；两处都算已信任
    return inStore(false) || inStore(true);
#else
    const QString installed = QString::fromLatin1(kLinuxCertPath);
    QFile installedFile(installed);
    if (!installedFile.exists())
        return false;
    const QString local = findCaCert();
    if (!local.isEmpty()) {
        QFile localFile(local);
        if (localFile.open(QIODevice::ReadOnly) && installedFile.open(QIODevice::ReadOnly))
            return localFile.readAll() == installedFile.readAll();
    }
    return true;
#endif
}

bool MainWindow::confirmCertInstall(bool needGenerate)
{
    QString info = tr("将把 UnblockNeteaseMusic 的 CA 证书写入系统根证书信任库，需要管理员权限。\n\n"
                      "风险提示：该 CA 证书由上游以固定文件分发给所有用户，对应的私钥并非仅本机持有。"
                      "信任它意味着持有该私钥的任何人都可能对这台电脑上的 HTTPS 站点进行中间人解密。\n\n"
                      "仅在了解并接受此风险时继续；以后可在本页取消勾选来移除该证书。");
    if (needGenerate) {
        info += tr("\n\n当前未启用 HTTPS 且缺少 ca.crt：继续后将自动开启 HTTPS 端口 %1、"
                   "启动 server 生成证书，再请求管理员权限安装。")
                    .arg(ServerConfig::kDefaultHttpsPort);
    }
    QMessageBox box(this);
    box.setIcon(QMessageBox::Warning);
    box.setWindowTitle(tr("信任 CA 证书"));
    box.setText(tr("确认信任 UnblockNeteaseMusic CA？"));
    box.setInformativeText(info);
    auto *ok = box.addButton(tr("继续安装"), QMessageBox::AcceptRole);
    auto *cancel = box.addButton(tr("取消"), QMessageBox::RejectRole);
    box.setDefaultButton(cancel);
    box.setEscapeButton(cancel);
    box.exec();
    return box.clickedButton() == ok;
}

bool MainWindow::confirmCertRemoval()
{
    QMessageBox box(this);
    box.setIcon(QMessageBox::Question);
    box.setWindowTitle(tr("移除 CA 证书"));
    box.setText(tr("确认从系统根证书信任库移除 UnblockNeteaseMusic CA？"));
    box.setInformativeText(tr("需要管理员权限。移除后系统将不再信任该 CA，HTTPS 拦截可能失效，但不影响 HTTP 代理。"));
    auto *ok = box.addButton(tr("移除"), QMessageBox::DestructiveRole);
    auto *cancel = box.addButton(tr("取消"), QMessageBox::RejectRole);
    box.setDefaultButton(cancel);
    box.setEscapeButton(cancel);
    box.exec();
    return box.clickedButton() == ok;
}

void MainWindow::setCertBusy(bool busy)
{
    m_certBusy = busy;
    m_cert->setEnabled(!busy);
}

void MainWindow::launchCertProcess(const QString &program, const QStringList &args)
{
    auto *proc = new QProcess(this);
    m_certProc = proc;
    connect(proc, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished),
            this, &MainWindow::onCertProcessFinished);
    connect(proc, &QProcess::errorOccurred, this, [this, proc](QProcess::ProcessError e) {
        if (e != QProcess::FailedToStart || proc != m_certProc)
            return;
        const QString reason = proc->errorString();
        m_certProc = nullptr;
        proc->deleteLater();
        finishCertOperation(tr("无法启动授权程序：%1").arg(reason));
    });
    proc->start(program, args);
}

void MainWindow::beginCertInstall(const QString &cert)
{
    setCertBusy(true);
    m_certInstalling = true;
#ifdef Q_OS_WIN
    const QString ps = systemToolPath(QStringLiteral("powershell.exe"));
    const QString certutil = systemToolPath(QStringLiteral("certutil.exe"));
    const QString inner = QStringLiteral(
        "$ErrorActionPreference='Stop'; "
        "& '%1' -addstore -f root '%2' | Out-Null; "
        "exit $LASTEXITCODE").arg(PowerShell::singleQuote(certutil), PowerShell::singleQuote(cert));
    onLog(tr("已请求管理员权限安装 CA 证书，请在 UAC 窗口确认…"));
    launchCertProcess(ps, windowsElevationArgs(inner));
#else
    const QString pkexec = QStandardPaths::findExecutable(QStringLiteral("pkexec"));
    if (pkexec.isEmpty()) {
        finishCertOperation(tr("无法启动授权程序：未找到 pkexec"));
        return;
    }
    const QString script = QStringLiteral(
        "install -m 0644 \"$1\" ") + QString::fromLatin1(kLinuxCertPath)
        + QStringLiteral(" && update-ca-certificates >/dev/null 2>&1");
    onLog(tr("已请求管理员权限安装 CA 证书，请输入授权密码…"));
    launchCertProcess(pkexec, { QStringLiteral("sh"), QStringLiteral("-c"), script,
                                QStringLiteral("sh"), cert });
#endif
}

void MainWindow::beginCertRemoval()
{
    setCertBusy(true);
    m_certInstalling = false;
#ifdef Q_OS_WIN
    const QString ps = systemToolPath(QStringLiteral("powershell.exe"));
    const QString certutil = systemToolPath(QStringLiteral("certutil.exe"));
    const QString fingerprint = CertHelpers::sha1Fingerprint(findCaCert());
    const QString target = fingerprint.isEmpty() ? QString::fromLatin1(kCertSubjectCn) : fingerprint;
    const QString quotedTarget = PowerShell::singleQuote(target);
    const QString inner = QStringLiteral(
        "$ErrorActionPreference='Continue'; $rc=1; "
        "& '%1' -delstore root '%2' | Out-Null; if ($LASTEXITCODE -eq 0) { $rc=0 }; "
        "& '%1' -user -delstore root '%2' | Out-Null; if ($LASTEXITCODE -eq 0) { $rc=0 }; "
        "exit $rc").arg(PowerShell::singleQuote(certutil), quotedTarget);
    onLog(tr("已请求管理员权限移除 CA 证书，请在 UAC 窗口确认…"));
    launchCertProcess(ps, windowsElevationArgs(inner));
#else
    const QString pkexec = QStandardPaths::findExecutable(QStringLiteral("pkexec"));
    if (pkexec.isEmpty()) {
        finishCertOperation(tr("无法启动授权程序：未找到 pkexec"));
        return;
    }
    const QString script = QStringLiteral("rm -f ") + QString::fromLatin1(kLinuxCertPath)
                           + QStringLiteral(" && update-ca-certificates >/dev/null 2>&1");
    onLog(tr("已请求管理员权限移除 CA 证书，请输入授权密码…"));
    launchCertProcess(pkexec, { QStringLiteral("sh"), QStringLiteral("-c"), script });
#endif
}

void MainWindow::onCertClicked(bool checked)
{
    if (m_certBusy) {
        m_cert->setChecked(certificateInstalled());
        return;
    }

    if (checked) {
        const QString existing = findCaCert();
        if (existing.isEmpty() && m_cfg.httpsPort != 0) {
            onLog(tr("未找到 ca.crt：证书文件需与程序同目录（完整安装包自带）。请解压完整包，或从上游仓库获取 ca.crt 放到程序目录"));
            m_cert->setChecked(false);
            return;
        }
        const bool needGenerate = existing.isEmpty();
        if (!confirmCertInstall(needGenerate)) {
            m_cert->setChecked(false);
            return;
        }
        if (!existing.isEmpty()) {
            beginCertInstall(existing);
            return;
        }

        // ca.crt 由 server 在启用 HTTPS 后首次启动生成：开启 23333 并启动/重启 server
        const quint16 previousHttpsPort = m_cfg.httpsPort;
        m_cfg.httpsPort = ServerConfig::kDefaultHttpsPort;
        m_httpsPort->setValue(m_cfg.httpsPort);
        QSettings s;
        m_cfg.save(&s);
        s.sync();
        if (s.status() != QSettings::NoError) {
            m_cfg.httpsPort = previousHttpsPort;
            m_httpsPort->setValue(previousHttpsPort);
            onLog(tr("保存 HTTPS 配置失败，无法生成 ca.crt"));
            m_cert->setChecked(false);
            return;
        }
        m_mgr.setConfig(m_cfg);
        bool launched = true;
        if (m_mgr.running())
            m_mgr.restart();
        else
            launched = m_mgr.start();
        if (!launched) {
            onLog(tr("无法启动 server，不能生成 ca.crt；请先检查 server 是否完整"));
            m_cert->setChecked(false);
            return;
        }
        onLog(tr("ca.crt 需 HTTPS 模式生成：已自动启用 HTTPS 端口 %1 并启动 server，等待证书生成…")
                  .arg(m_cfg.httpsPort));
        setCertBusy(true);
        m_certTries = 0;
        if (!m_certPoll) {
            m_certPoll = new QTimer(this);
            m_certPoll->setInterval(kCertPollIntervalMs);
            connect(m_certPoll, &QTimer::timeout, this, &MainWindow::onCertPollTimeout);
        }
        m_certPoll->start();
        return;
    }

    if (!confirmCertRemoval()) {
        m_cert->setChecked(true);
        return;
    }
    beginCertRemoval();
}

void MainWindow::onCertPollTimeout()
{
    const QString cert = findCaCert();
    if (!cert.isEmpty()) {
        if (m_certPoll)
            m_certPoll->stop();
        onLog(tr("ca.crt 已生成，开始安装…"));
        beginCertInstall(cert);
        return;
    }
    if (++m_certTries >= kCertPollMaxTries) {
        if (m_certPoll)
            m_certPoll->stop();
        finishCertOperation(tr("等待 ca.crt 超时（%1s）：请检查 server 日志（端口是否被占用、server 能否启动），"
                               "或确认 ca.crt 位于程序目录")
                                .arg(kCertPollMaxTries * kCertPollIntervalMs / 1000));
    }
}

void MainWindow::onCertProcessFinished(int exitCode, QProcess::ExitStatus status)
{
    auto *proc = qobject_cast<QProcess *>(sender());
    if (!proc || proc != m_certProc)
        return;
    m_certProc = nullptr;
    proc->deleteLater();
    Q_UNUSED(status)

    const bool installed = certificateInstalled();
    if (m_certInstalling) {
        finishCertOperation(installed
                                ? tr("CA 证书已安装并确认写入系统信任库")
                                : tr("CA 证书安装未完成（exit=%1）：可能取消了 UAC/授权，或安装失败").arg(exitCode));
    } else {
        finishCertOperation(!installed
                                ? tr("CA 证书已从系统信任库移除")
                                : tr("CA 证书移除未完成（exit=%1）：可能取消了 UAC/授权，或移除失败").arg(exitCode));
    }
}

void MainWindow::finishCertOperation(const QString &message)
{
    onLog(message);
    if (m_certPoll)
        m_certPoll->stop();
    setCertBusy(false);
    m_cert->setChecked(certificateInstalled());
}

/* ---------- 日志与状态 ---------- */
void MainWindow::onLog(const QString &line)
{
    m_log->appendPlainText(line);
    qInfo("%s", qUtf8Printable(line));
}

void MainWindow::onStateChanged(ServerManager::State state)
{
    updateStatusUI(state);
    updateSubText(state);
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
