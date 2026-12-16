#include "gui/mainwindow.h"

#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QCloseEvent>
#include <QClipboard>
#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QMouseEvent>
#include <QScrollBar>
#include <QSettings>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QStandardPaths>
#include <QUrl>
#include <QVBoxLayout>

#include "core/certhelpers.h"
#include "core/powershell.h"
#include "gui/autostart.h"
#include "gui/icons.h"
#include "gui/sourcedialog.h"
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

    initLogFile();
    connect(&m_mgr, &ServerManager::log, this, &MainWindow::onLog);
    connect(&m_mgr, &ServerManager::stateChanged, this, &MainWindow::onStateChanged);
    m_tick.setInterval(1000);
    connect(&m_tick, &QTimer::timeout, this, &MainWindow::onTick);

    refreshCertificateState();
    updateStatusUI(ServerManager::State::Stopped);
    updateSubText(ServerManager::State::Stopped);
    buildTray();
    updateStatusDetails();
    updateTrayMenu();
    m_mgr.start(); // 启动即自动拉起 server
    updateStatusUI(m_mgr.state());
    updateSubText(m_mgr.state());
    updateStatusDetails();
    m_tick.start();
}

void MainWindow::buildTray()
{
    m_trayMenu = new QMenu(this);
    m_trayStatus = m_trayMenu->addAction(QString());
    m_trayStatus->setEnabled(false);
    m_trayPower = m_trayMenu->addAction(tr("停止 server"), this, &MainWindow::onPower);
    m_trayCopy = m_trayMenu->addAction(tr("复制代理地址"), this, [this]() {
        QGuiApplication::clipboard()->setText(proxyAddress());
    });
    m_trayMenu->addSeparator();

    m_traySourceMenu = m_trayMenu->addMenu(tr("切换音源"));
    const QList<SourcePreset> presets = SourcePresets::all();
    for (const SourcePreset &preset : presets) {
        QAction *action = m_traySourceMenu->addAction(preset.label);
        action->setCheckable(true);
        action->setData(preset.sources);
        const QString sources = preset.sources;
        connect(action, &QAction::triggered, this, [this, sources]() { applySourcesNow(sources); });
    }
    m_traySourceMenu->addSeparator();
    m_traySourceMenu->addAction(tr("更多音源设置…"), this, [this]() {
        showNormal();
        raise();
        activateWindow();
        openSourceDialog();
    });

    m_trayMenu->addSeparator();
    m_trayMenu->addAction(tr("打开主界面"), this, [this]() {
        showNormal();
        raise();
        activateWindow();
    });
    m_trayMenu->addAction(tr("退出"), qApp, [this]() {
        m_quitting = true;
        if (close())
            qApp->quit();
        else
            m_quitting = false;
    });
    m_tray = new QSystemTrayIcon(Icons::appIcon(), this);
    m_tray->setContextMenu(m_trayMenu);
    m_tray->setToolTip(QStringLiteral("UNMDesk"));
    connect(m_tray, &QSystemTrayIcon::activated, this, [this](QSystemTrayIcon::ActivationReason r) {
        if (r == QSystemTrayIcon::Trigger || r == QSystemTrayIcon::DoubleClick) {
            showNormal();
            raise();
            activateWindow();
        }
    });
    connect(m_trayMenu, &QMenu::aboutToShow, this, &MainWindow::updateTrayMenu);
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

    m_updateBtn = new QPushButton(tr("检查更新 ↗"), this);
    m_updateBtn->setObjectName(QStringLiteral("sideLink"));
    m_updateBtn->setCursor(Qt::PointingHandCursor);
    connect(m_updateBtn, &QPushButton::clicked, this, []() {
        QDesktopServices::openUrl(QUrl(QStringLiteral("https://github.com/Asunano/unmdesk/releases/latest")));
    });
    lay->addWidget(m_updateBtn);

    // 版本号统一来源：CMake 从 SERVER_VERSION 注入 UNMDESK_SERVER_VERSION
    auto *foot = new QLabel(QStringLiteral("v" UNMDESK_VERSION " · server " UNMDESK_SERVER_VERSION), this);
    foot->setObjectName(QStringLiteral("foot"));
    foot->setToolTip(tr("当前使用的 server 程序：%1")
                         .arg(m_mgr.programDescription().isEmpty() ? tr("未找到") : m_mgr.programDescription()));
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
    updateStatusDetails();
}

void MainWindow::switchPage(int idx)
{
    if (m_stack && m_stack->currentIndex() == 2 && idx != 2 && m_dirty) {
        const auto answer = QMessageBox::question(
            this, tr("未保存的更改"),
            tr("配置页有未保存的更改，离开将丢弃这些修改。\n\n确定要离开吗？"),
            QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
        if (answer != QMessageBox::Yes) {
            m_navState->setChecked(m_stack->currentIndex() == 0);
            m_navLog->setChecked(m_stack->currentIndex() == 1);
            m_navCfg->setChecked(m_stack->currentIndex() == 2);
            return;
        }
        loadFieldsFromConfig();
        setDirty(false);
    }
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

    auto *title = new QLabel(tr("在网易云客户端中设置 HTTP 代理为"), this);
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

    auto *details = new QWidget(this);
    details->setObjectName(QStringLiteral("statusCard"));
    details->setMaximumWidth(560);
    auto *dl = new QVBoxLayout(details);
    dl->setContentsMargins(16, 12, 16, 12);
    dl->setSpacing(8);

    m_httpsSummary = new QLabel(details);
    m_httpsSummary->setObjectName(QStringLiteral("statusRow"));
    m_httpsSummary->setWordWrap(true);
    m_sourceSummary = new QLabel(details);
    m_sourceSummary->setObjectName(QStringLiteral("statusRow"));
    m_sourceSummary->setWordWrap(true);
    m_modeSummary = new QLabel(details);
    m_modeSummary->setObjectName(QStringLiteral("statusRow"));
    dl->addWidget(m_httpsSummary);
    dl->addWidget(m_sourceSummary);
    dl->addWidget(m_modeSummary);

    auto *actions = new QHBoxLayout;
    actions->setSpacing(8);
    m_sourceSwitchBtn = new QPushButton(tr("切换音源…"), details);
    m_sourceSwitchBtn->setObjectName(QStringLiteral("miniBtn"));
    m_sourceSwitchBtn->setCursor(Qt::PointingHandCursor);
    connect(m_sourceSwitchBtn, &QPushButton::clicked, this, &MainWindow::openSourceDialog);
    m_httpsManageBtn = new QPushButton(tr("管理 HTTPS / 证书"), details);
    m_httpsManageBtn->setObjectName(QStringLiteral("miniBtn"));
    m_httpsManageBtn->setCursor(Qt::PointingHandCursor);
    connect(m_httpsManageBtn, &QPushButton::clicked, this, [this]() { switchPage(2); });
    m_pacBtn = new QPushButton(tr("复制 PAC 地址"), details);
    m_pacBtn->setObjectName(QStringLiteral("miniBtn"));
    m_pacBtn->setCursor(Qt::PointingHandCursor);
    connect(m_pacBtn, &QPushButton::clicked, this, [this]() {
        const QString pac = QStringLiteral("http://%1/proxy.pac").arg(proxyAddress());
        QGuiApplication::clipboard()->setText(pac);
        onLog(tr("已复制 PAC 地址：%1").arg(pac));
    });
    actions->addWidget(m_sourceSwitchBtn);
    actions->addWidget(m_httpsManageBtn);
    actions->addWidget(m_pacBtn);
    actions->addStretch(1);
    dl->addLayout(actions);

    m_errorLabel = new QLabel(this);
    m_errorLabel->setObjectName(QStringLiteral("statusError"));
    m_errorLabel->setAlignment(Qt::AlignCenter);
    m_errorLabel->setWordWrap(true);
    m_errorLabel->setMaximumWidth(580);
    m_errorLabel->hide();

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
    lay->addWidget(m_errorLabel, 0, Qt::AlignCenter);
    lay->addSpacing(10);
    lay->addWidget(details, 0, Qt::AlignHCenter);
    lay->addSpacing(12);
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
    return src.isEmpty() ? tr("上游默认（kugou · bodian · migu · ytdlp）")
                         : src.join(QStringLiteral(" → "));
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
    updateStatusUI(m_mgr.state());
    updateSubText(m_mgr.state());
    updateStatusDetails();
    updateTrayMenu();
}

void MainWindow::onTick()
{
    updateSubText(m_mgr.state());
    updateTrayMenu();
}

void MainWindow::updateStatusUI(ServerManager::State state)
{
    using State = ServerManager::State;
    const Theme::C c = Theme::isDark() ? Theme::dark() : Theme::light();
    const QString ok = QString::fromLatin1(c.ok);
    const QString err = QString::fromLatin1(c.err);
    const QString warn = QString::fromLatin1(c.warn);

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

    m_addr->setEnabled(true);
    updateAddressDisplay();
}

void MainWindow::updateSubText(ServerManager::State state)
{
    using State = ServerManager::State;
    switch (state) {
    case State::Running: {
        const qint64 secs = qMax<qint64>(0, QDateTime::currentSecsSinceEpoch() - m_mgr.startedAtSecs());
        const qint64 h = secs / 3600, m = (secs % 3600) / 60;
        const QString uptime = tr("运行 %1 时 %2 分")
                                   .arg(h)
                                   .arg(m, 2, 10, QLatin1Char('0'));
        m_sub->setText(m_mgr.readyConfirmed() ? uptime : tr("已启动（未确认端口监听）· %1").arg(uptime));
        break;
    }
    case State::Starting:
        m_sub->setText(tr("正在启动 server，等待就绪…"));
        break;
    case State::Stopping:
        m_sub->setText(tr("正在停止 server…"));
        break;
    case State::Stopped:
        m_sub->setText(tr("server 未运行"));
        break;
    }

    if (state == State::Stopped && !m_mgr.lastError().isEmpty()) {
        const Theme::C c = Theme::isDark() ? Theme::dark() : Theme::light();
        m_errorLabel->setText(tr("最近错误：%1").arg(m_mgr.lastError()));
        m_errorLabel->setStyleSheet(QStringLiteral("color: %1;").arg(QString::fromLatin1(c.err)));
        m_errorLabel->show();
    } else {
        m_errorLabel->hide();
    }
}

void MainWindow::updateStatusDetails()
{
    if (!m_httpsSummary || !m_sourceSummary || !m_modeSummary)
        return;
    const Theme::C c = Theme::isDark() ? Theme::dark() : Theme::light();
    const QString ok = QString::fromLatin1(c.ok);
    const QString warn = QString::fromLatin1(c.warn);
    const QString err = QString::fromLatin1(c.err);
    const QString dim = QString::fromLatin1(c.dim);
    const QString text = QString::fromLatin1(c.text);
    const auto applyColor = [](QLabel *label, const QString &color) {
        label->setStyleSheet(QStringLiteral("color: %1;").arg(color));
    };

    const QDateTime now = QDateTime::currentDateTime();
    const bool hasCertInfo = m_certInfo.ok;
    const bool certExpired = hasCertInfo && m_certInfo.notAfter.isValid() && m_certInfo.notAfter <= now;
    const bool certExpiring = hasCertInfo && !certExpired && m_certInfo.notAfter.isValid()
                              && now.daysTo(m_certInfo.notAfter) < 30;
    const QString dateText = (hasCertInfo && m_certInfo.notAfter.isValid())
                                 ? m_certInfo.notAfter.toString(QStringLiteral("yyyy-MM-dd"))
                                 : QString();

    QString httpsText, httpsColor;
    if (m_cfg.httpsPort == 0) {
        httpsText = m_certInstalled
                        ? tr("HTTPS 拦截：未启用（HTTPS 端口为 0；CA 证书已信任）")
                        : tr("HTTPS 拦截：未启用（新版网易云客户端可能需要 HTTPS）");
        httpsColor = dim;
    } else if (!m_certInstalled) {
        httpsText = tr("HTTPS 拦截：已启用（内部端口 %1），但 CA 未受信任 —— 新版客户端可能无法播放")
                        .arg(m_cfg.httpsPort);
        httpsColor = warn;
    } else if (!hasCertInfo) {
        httpsText = tr("HTTPS 拦截：已启用（内部端口 %1），CA 已信任，但未找到 ca.crt，无法核验有效期")
                        .arg(m_cfg.httpsPort);
        httpsColor = warn;
    } else if (certExpired) {
        httpsText = tr("HTTPS 拦截：CA 证书已过期（%1），请更新 ca.crt 后重新安装").arg(dateText);
        httpsColor = err;
    } else if (certExpiring) {
        httpsText = tr("HTTPS 拦截：已启用（内部端口 %1）· CA 已信任，但证书即将过期（%2）")
                        .arg(m_cfg.httpsPort)
                        .arg(dateText);
        httpsColor = warn;
    } else {
        httpsText = tr("HTTPS 拦截：已启用（内部端口 %1）· CA 已信任（有效期至 %2）")
                        .arg(m_cfg.httpsPort)
                        .arg(dateText);
        httpsColor = ok;
    }
    m_httpsSummary->setText(httpsText);
    applyColor(m_httpsSummary, httpsColor);

    const QStringList src = m_cfg.parsedSources();
    QString srcText;
    QString srcColor = text;
    if (src.isEmpty()) {
        srcText = tr("音源：上游默认（kugou · bodian · migu · ytdlp）");
    } else if (src.size() == 1) {
        srcText = tr("音源：%1（仅单源，部分歌曲可能无可用音源）").arg(src.first());
        srcColor = warn;
    } else {
        srcText = tr("音源：%1（按顺序优先）").arg(src.join(QStringLiteral(" → ")));
    }
    m_sourceSummary->setText(srcText);
    applyColor(m_sourceSummary, srcColor);

    m_modeSummary->setText(m_cfg.strict ? tr("严格模式：已开启（仅处理网易云域名）") : tr("严格模式：已关闭"));
    applyColor(m_modeSummary, dim);
    updateTrayMenu();
}

void MainWindow::updateTrayMenu()
{
    if (!m_tray || !m_trayMenu || !m_trayStatus || !m_trayPower)
        return;
    using State = ServerManager::State;
    QString stateText;
    switch (m_mgr.state()) {
    case State::Starting:
        stateText = tr("启动中…");
        break;
    case State::Running:
        stateText = m_mgr.readyConfirmed() ? tr("运行中（已就绪）") : tr("运行中（未确认端口监听）");
        break;
    case State::Stopping:
        stateText = tr("正在停止…");
        break;
    case State::Stopped:
        stateText = m_mgr.retryPending() ? tr("等待自动重试") : tr("已停止");
        break;
    }
    if (m_mgr.state() == State::Running || m_mgr.state() == State::Starting)
        stateText += QStringLiteral(" · ") + proxyAddress();
    m_trayStatus->setText(tr("状态：%1").arg(stateText));
    m_trayPower->setText(m_mgr.state() == State::Stopped ? tr("启动 server") : tr("停止 server"));
    m_trayPower->setEnabled(m_mgr.state() != State::Stopping);

    if (m_traySourceMenu) {
        const QString current = m_cfg.normalizedSources();
        const QList<QAction *> actions = m_traySourceMenu->actions();
        for (QAction *action : actions) {
            if (action->isCheckable())
                action->setChecked(action->data().toString() == current);
        }
    }
    m_tray->setToolTip(QStringLiteral("UNMDesk · %1").arg(stateText));
}

/* ---------- 日志页 ---------- */
QWidget *MainWindow::buildLogPage()
{
    auto *page = new QWidget(this);
    auto *lay = new QVBoxLayout(page);
    lay->setContentsMargins(22, 22, 22, 22);
    lay->setSpacing(12);

    auto *header = new QHBoxLayout;
    header->setSpacing(8);
    auto *hd = new QLabel(tr("实时日志 · 最近 2000 行"), this);
    hd->setObjectName(QStringLiteral("pageHd"));
    header->addWidget(hd);
    header->addStretch(1);

    m_logAutoScrollBtn = new QPushButton(tr("自动滚动：开"), this);
    m_logAutoScrollBtn->setObjectName(QStringLiteral("miniBtn"));
    m_logAutoScrollBtn->setCheckable(true);
    m_logAutoScrollBtn->setChecked(true);
    m_logAutoScrollBtn->setCursor(Qt::PointingHandCursor);
    connect(m_logAutoScrollBtn, &QPushButton::toggled, this, [this](bool on) {
        m_logAutoScroll = on;
        m_logAutoScrollBtn->setText(on ? tr("自动滚动：开") : tr("自动滚动：关"));
        if (on && m_log)
            m_log->verticalScrollBar()->setValue(m_log->verticalScrollBar()->maximum());
    });
    m_logCopyBtn = new QPushButton(tr("复制全部"), this);
    m_logCopyBtn->setObjectName(QStringLiteral("miniBtn"));
    m_logCopyBtn->setCursor(Qt::PointingHandCursor);
    connect(m_logCopyBtn, &QPushButton::clicked, this, [this]() {
        QGuiApplication::clipboard()->setText(m_log->toPlainText());
        m_logCopyBtn->setText(tr("已复制 ✓"));
        QTimer::singleShot(1500, this, [this]() {
            if (m_logCopyBtn)
                m_logCopyBtn->setText(tr("复制全部"));
        });
    });
    m_logClearBtn = new QPushButton(tr("清空"), this);
    m_logClearBtn->setObjectName(QStringLiteral("miniBtn"));
    m_logClearBtn->setCursor(Qt::PointingHandCursor);
    connect(m_logClearBtn, &QPushButton::clicked, this, [this]() { m_log->clear(); });
    m_logFolderBtn = new QPushButton(tr("打开日志目录"), this);
    m_logFolderBtn->setObjectName(QStringLiteral("miniBtn"));
    m_logFolderBtn->setCursor(Qt::PointingHandCursor);
    connect(m_logFolderBtn, &QPushButton::clicked, this, [this]() {
        QDesktopServices::openUrl(QUrl::fromLocalFile(m_logDir));
    });
    header->addWidget(m_logAutoScrollBtn);
    header->addWidget(m_logCopyBtn);
    header->addWidget(m_logClearBtn);
    header->addWidget(m_logFolderBtn);
    lay->addLayout(header);

    m_log = new QPlainTextEdit(this);
    m_log->setObjectName(QStringLiteral("logView"));
    m_log->setReadOnly(true);
    m_log->setMaximumBlockCount(2000);
    lay->addWidget(m_log, 1);
    return page;
}

void MainWindow::initLogFile()
{
    const QString base = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    m_logDir = QDir(base).filePath(QStringLiteral("logs"));
    QDir().mkpath(m_logDir);
    m_logFile.setFileName(QDir(m_logDir).filePath(QStringLiteral("unmdesk.log")));
    m_logFile.open(QIODevice::WriteOnly | QIODevice::Append | QIODevice::Text);
}

void MainWindow::rotateLogFile()
{
    const QString path = m_logFile.fileName();
    m_logFile.close();
    const QString old = path + QStringLiteral(".old");
    QFile::remove(old);
    QFile::rename(path, old);
    m_logFile.setFileName(path);
    m_logFile.open(QIODevice::WriteOnly | QIODevice::Append | QIODevice::Text);
}

void MainWindow::appendLogFile(const QString &line)
{
    if (!m_logFile.isOpen())
        return;
    if (m_logFile.size() > 2 * 1024 * 1024)
        rotateLogFile();
    if (!m_logFile.isOpen())
        return;
    const QString stamped = QStringLiteral("[%1] %2\n")
                                .arg(QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd HH:mm:ss")), line);
    m_logFile.write(stamped.toUtf8());
    m_logFile.flush();
}

/* ---------- 配置页 ---------- */
QWidget *MainWindow::buildConfigPage()
{
    auto *page = new QWidget(this);
    auto *outer = new QVBoxLayout(page);
    outer->setContentsMargins(22, 22, 22, 22);
    outer->setSpacing(12);

    auto *header = new QHBoxLayout;
    auto *hd = new QLabel(tr("配置 · 保存后自动重启运行中的 server（CA 证书开关立即生效）"), this);
    hd->setObjectName(QStringLiteral("pageHd"));
    header->addWidget(hd);
    header->addStretch(1);
    m_dirtyLabel = new QLabel(tr("● 有未保存的更改"), this);
    m_dirtyLabel->setObjectName(QStringLiteral("dirtyLabel"));
    m_dirtyLabel->hide();
    header->addWidget(m_dirtyLabel);
    outer->addLayout(header);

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
    m_httpsHint = new QLabel(this);
    m_httpsHint->setObjectName(QStringLiteral("hintLabel"));
    m_httpsHint->setWordWrap(true);
    lay->addWidget(m_httpsHint);

    m_sources = new QLineEdit(this);
    m_sources->setReadOnly(true);
    m_sources->setFocusPolicy(Qt::NoFocus);
    m_sources->setText(m_cfg.normalizedSources());
    m_sources->setPlaceholderText(tr("上游默认（kugou · bodian · migu · ytdlp）"));
    m_sources->setToolTip(tr("点击右侧“选择音源…”按优先级勾选；全部不选 = 上游默认"));
    m_editSourcesBtn = new QPushButton(tr("选择音源…"), this);
    m_editSourcesBtn->setObjectName(QStringLiteral("miniBtn"));
    m_editSourcesBtn->setCursor(Qt::PointingHandCursor);
    connect(m_editSourcesBtn, &QPushButton::clicked, this, &MainWindow::chooseSourcesForForm);
    auto *sourceRow = new QWidget(this);
    auto *sourceLay = new QHBoxLayout(sourceRow);
    sourceLay->setContentsMargins(0, 0, 0, 0);
    sourceLay->setSpacing(8);
    sourceLay->addWidget(m_sources, 1);
    sourceLay->addWidget(m_editSourcesBtn);
    addRow(tr("音源（靠前优先）"), sourceRow);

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
    connect(m_cert, &QCheckBox::clicked, this, &MainWindow::onCertClicked);
    lay->addWidget(m_cert);

    lay->addStretch(1);
    m_configFeedback = new QLabel(this);
    m_configFeedback->setWordWrap(true);
    m_configFeedback->hide();
    lay->addWidget(m_configFeedback);

    auto *btns = new QHBoxLayout;
    btns->addStretch(1);
    m_restoreBtn = new QPushButton(tr("恢复服务器默认"), this);
    m_restoreBtn->setObjectName(QStringLiteral("sbtn"));
    m_restoreBtn->setToolTip(tr("仅重置监听地址/端口/音源/严格模式；不影响开机自启与 CA 证书（会先确认）"));
    m_saveBtn = new QPushButton(tr("保存并应用"), this);
    m_saveBtn->setObjectName(QStringLiteral("saveBtn"));
    connect(m_restoreBtn, &QPushButton::clicked, this, &MainWindow::onRestoreDefaults);
    connect(m_saveBtn, &QPushButton::clicked, this, &MainWindow::onSaveConfig);
    btns->addWidget(m_restoreBtn);
    btns->addWidget(m_saveBtn);
    lay->addLayout(btns);

    connect(m_host, &QLineEdit::textChanged, this, [this](const QString &) { markDirty(); });
    connect(m_port, QOverload<int>::of(&QSpinBox::valueChanged), this, [this](int) { markDirty(); });
    connect(m_httpsPort, QOverload<int>::of(&QSpinBox::valueChanged), this, [this](int) {
        markDirty();
        refreshHttpsHint();
    });
    connect(m_sources, &QLineEdit::textChanged, this, [this](const QString &) { markDirty(); });
    connect(m_strict, &QCheckBox::toggled, this, [this](bool) { markDirty(); });
    connect(m_autostart, &QCheckBox::toggled, this, [this](bool) { markDirty(); });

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
        showConfigFeedback(err, false);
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

    const bool runtimeChanged = next.host != m_cfg.host || next.port != m_cfg.port
                                || next.httpsPort != m_cfg.httpsPort || next.sources != m_cfg.sources
                                || next.strict != m_cfg.strict;
    const bool wasActive = m_mgr.running();
    if (wasActive && runtimeChanged) {
        const auto answer = QMessageBox::question(
            this, tr("重启 server"),
            tr("保存后需要重启正在运行的 server，当前播放可能短暂中断。\n\n是否继续保存并重启？"),
            QMessageBox::Yes | QMessageBox::No, QMessageBox::Yes);
        if (answer != QMessageBox::Yes)
            return;
    }

    QSettings s;
    next.save(&s);
    s.sync();
    if (s.status() != QSettings::NoError) {
        const QString message = tr("无法写入配置文件（QSettings 状态 %1）").arg(int(s.status()));
        showConfigFeedback(message, false);
        QMessageBox::critical(this, tr("保存失败"),
                              message);
        return;
    }

    QString autoErr;
    const bool autoSaved = AutoStart::setEnabled(m_autostart->isChecked(), &autoErr);
    if (!autoSaved) {
        onLog(tr("设置开机自启失败：%1").arg(autoErr));
    }

    m_cfg = next;
    loadFieldsFromConfig();
    setDirty(false);
    m_mgr.setConfig(m_cfg);

    if (wasActive && runtimeChanged) {
        m_mgr.restart();
        onLog(tr("配置已保存，正在重启 server…"));
        showConfigFeedback(autoSaved ? tr("已保存，server 正在重启…")
                                     : tr("已保存并重启 server；但开机自启设置失败：%1").arg(autoErr),
                           autoSaved);
    } else if (wasActive) {
        onLog(tr("配置已保存（仅系统设置变化，无需重启 server）"));
        showConfigFeedback(autoSaved ? tr("已保存（无需重启 server）")
                                     : tr("已保存；但开机自启设置失败：%1").arg(autoErr),
                           autoSaved);
    } else {
        onLog(tr("配置已保存（server 未运行；等待中的自动重启会使用新配置）"));
        showConfigFeedback(autoSaved ? tr("已保存（server 当前未运行，不会自动启动）")
                                     : tr("已保存；但开机自启设置失败：%1").arg(autoErr),
                           autoSaved);
    }
    updateStatusUI(m_mgr.state());
    updateSubText(m_mgr.state());
    updateStatusDetails();
    updateTrayMenu();
    refreshHttpsHint();
}

void MainWindow::onRestoreDefaults()
{
    const auto confirm = QMessageBox::question(
        this, tr("恢复服务器默认"),
        tr("将把监听地址、端口、音源、严格模式重置为默认值；不影响开机自启与 CA 证书。\n\n确定继续吗？"),
        QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
    if (confirm != QMessageBox::Yes)
        return;

    ServerConfig defaults;
    QSettings s;
    defaults.save(&s);
    s.sync();
    if (s.status() != QSettings::NoError) {
        QMessageBox::critical(this, tr("保存失败"),
                              tr("无法写入配置文件（QSettings 状态 %1）").arg(int(s.status())));
        return;
    }

    const bool runtimeChanged = defaults.host != m_cfg.host || defaults.port != m_cfg.port
                                || defaults.httpsPort != m_cfg.httpsPort || defaults.sources != m_cfg.sources
                                || defaults.strict != m_cfg.strict;
    const bool wasActive = m_mgr.running();
    m_cfg = defaults; // 回到默认值（音源留空 = 上游默认）
    loadFieldsFromConfig();
    setDirty(false);
    m_mgr.setConfig(m_cfg);
    if (wasActive && runtimeChanged) {
        m_mgr.restart();
        onLog(tr("已恢复默认配置，正在重启 server…"));
        showConfigFeedback(tr("已恢复服务器默认配置，server 正在重启…"), true);
    } else if (wasActive) {
        onLog(tr("已恢复默认配置（已是默认参数，无需重启 server）"));
        showConfigFeedback(tr("已恢复服务器默认配置"), true);
    } else {
        onLog(tr("已恢复默认配置（server 未运行；等待中的自动重启会使用新配置）"));
        showConfigFeedback(tr("已恢复服务器默认配置"), true);
    }
    updateStatusUI(m_mgr.state());
    updateSubText(m_mgr.state());
    updateStatusDetails();
    updateTrayMenu();
    refreshHttpsHint();
}

void MainWindow::loadFieldsFromConfig()
{
    if (!m_host)
        return;
    m_updatingFields = true;
    m_host->setText(m_cfg.host);
    m_port->setValue(m_cfg.port);
    m_httpsPort->setValue(m_cfg.httpsPort);
    m_sources->setText(m_cfg.normalizedSources());
    m_strict->setChecked(m_cfg.strict);
    if (m_autostart)
        m_autostart->setChecked(AutoStart::enabled());
    m_updatingFields = false;
    refreshHttpsHint();
}

void MainWindow::markDirty()
{
    if (m_updatingFields)
        return;
    setDirty(true);
}

void MainWindow::setDirty(bool dirty)
{
    m_dirty = dirty;
    if (m_dirtyLabel)
        m_dirtyLabel->setVisible(dirty);
}

void MainWindow::showConfigFeedback(const QString &text, bool ok)
{
    if (!m_configFeedback)
        return;
    const Theme::C c = Theme::isDark() ? Theme::dark() : Theme::light();
    m_configFeedback->setText(text);
    m_configFeedback->setStyleSheet(QStringLiteral("color: %1;")
                                        .arg(QString::fromLatin1(ok ? c.ok : c.err)));
    m_configFeedback->show();
    const QString expected = text;
    QTimer::singleShot(7000, this, [this, expected]() {
        if (m_configFeedback && m_configFeedback->text() == expected)
            m_configFeedback->hide();
    });
}

void MainWindow::openSourceDialog()
{
    SourceDialog dlg(m_cfg.sources, this);
    if (dlg.exec() == QDialog::Accepted)
        applySourcesNow(dlg.sources());
}

void MainWindow::chooseSourcesForForm()
{
    if (!m_sources)
        return;
    SourceDialog dlg(m_sources->text(), this);
    if (dlg.exec() == QDialog::Accepted)
        m_sources->setText(dlg.sources());
}

void MainWindow::applySourcesNow(const QString &sources)
{
    if (m_certBusy) {
        onLog(tr("证书操作进行中，请稍后再切换音源"));
        return;
    }
    ServerConfig next = m_cfg;
    next.sources = sources;
    next.sources = next.normalizedSources();
    if (next.sources == m_cfg.sources) {
        onLog(tr("音源未变化"));
        return;
    }

    QSettings s;
    next.save(&s);
    s.sync();
    if (s.status() != QSettings::NoError) {
        onLog(tr("切换音源失败：无法写入配置（状态 %1）").arg(int(s.status())));
        return;
    }

    const bool wasActive = m_mgr.running();
    m_cfg = next;
    if (m_sources) {
        m_updatingFields = true;
        m_sources->setText(m_cfg.sources);
        m_updatingFields = false;
    }
    m_mgr.setConfig(m_cfg);
    if (wasActive) {
        m_mgr.restart();
        onLog(tr("音源已切换为 %1，正在重启 server…").arg(sourcesLabel()));
    } else {
        onLog(tr("音源已切换为 %1（server 当前未运行）").arg(sourcesLabel()));
    }
    updateStatusUI(m_mgr.state());
    updateSubText(m_mgr.state());
    updateStatusDetails();
    updateTrayMenu();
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

void MainWindow::refreshCertificateState()
{
    m_certInstalled = certificateInstalled();
    m_certInfo = CertHelpers::readCertificate(findCaCert());
    if (m_cert && !m_certBusy)
        m_cert->setChecked(m_certInstalled);
    refreshHttpsHint();
    updateStatusDetails();
}

void MainWindow::refreshHttpsHint()
{
    if (!m_httpsHint || !m_httpsPort)
        return;
    const Theme::C c = Theme::isDark() ? Theme::dark() : Theme::light();
    const QString ok = QString::fromLatin1(c.ok);
    const QString warn = QString::fromLatin1(c.warn);
    const QString err = QString::fromLatin1(c.err);
    const QString dim = QString::fromLatin1(c.dim);

    const int port = m_httpsPort->value();
    const QDateTime now = QDateTime::currentDateTime();
    const bool hasCertInfo = m_certInfo.ok;
    const bool expired = hasCertInfo && m_certInfo.notAfter.isValid() && m_certInfo.notAfter <= now;
    const bool expiring = hasCertInfo && !expired && m_certInfo.notAfter.isValid()
                          && now.daysTo(m_certInfo.notAfter) < 30;
    const QString dateText = (hasCertInfo && m_certInfo.notAfter.isValid())
                                 ? m_certInfo.notAfter.toString(QStringLiteral("yyyy-MM-dd"))
                                 : QString();

    QString text, color;
    if (port == 0) {
        text = m_certInstalled
                   ? tr("HTTPS 未启用（HTTPS 端口为 0）；CA 已信任，但还需要设置 HTTPS 端口才能拦截 HTTPS 请求。")
                   : tr("HTTPS 未启用：新版网易云客户端可能要求 HTTPS 拦截。");
        color = dim;
    } else if (!m_certInstalled) {
        text = tr("已设置 HTTPS 端口 %1，但 CA 未受信任：请打开下方“信任 CA 证书”开关。").arg(port);
        color = warn;
    } else if (!hasCertInfo) {
        text = tr("HTTPS 端口 %1，CA 已信任，但未找到 ca.crt，无法核验有效期。").arg(port);
        color = warn;
    } else if (expired) {
        text = tr("CA 证书已过期（%1），请更新 ca.crt 后重新安装。").arg(dateText);
        color = err;
    } else if (expiring) {
        text = tr("HTTPS 已就绪（端口 %1）；CA 证书将于 %2 过期，请及时更新。").arg(port).arg(dateText);
        color = warn;
    } else {
        text = tr("HTTPS 已就绪（端口 %1）；CA 已受信任，有效期至 %2。").arg(port).arg(dateText);
        color = ok;
    }
    m_httpsHint->setText(text);
    m_httpsHint->setStyleSheet(QStringLiteral("color: %1;").arg(color));
}

bool MainWindow::confirmCertInstall(bool needGenerate, quint16 httpsPort)
{
    QString info = tr("将把 UnblockNeteaseMusic 的 CA 证书写入系统根证书信任库，需要管理员权限。\n\n"
                      "风险提示：该 CA 证书由上游以固定文件分发给所有用户，对应的私钥并非仅本机持有。"
                      "信任它意味着持有该私钥的任何人都可能对这台电脑上的 HTTPS 站点进行中间人解密。\n\n"
                      "仅在了解并接受此风险时继续；以后可在本页取消勾选来移除该证书。");
    if (needGenerate) {
        info += tr("\n\n缺少 ca.crt：继续后将使用 HTTPS 端口 %1、启动 server 生成证书，"
                   "再请求管理员权限安装。")
                    .arg(httpsPort);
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
    if (m_saveBtn)
        m_saveBtn->setEnabled(!busy);
    if (m_restoreBtn)
        m_restoreBtn->setEnabled(!busy);
    if (m_editSourcesBtn)
        m_editSourcesBtn->setEnabled(!busy);
    if (m_sourceSwitchBtn)
        m_sourceSwitchBtn->setEnabled(!busy);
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
    const QString subject = QString::fromLatin1(kCertSubjectCn);
    const QString inner = QStringLiteral(
        "$ErrorActionPreference='Continue'; "
        "& '%1' -delstore root '%3' | Out-Null; "
        "& '%1' -user -delstore root '%3' | Out-Null; "
        "& '%1' -addstore -f root '%2' | Out-Null; "
        "exit $LASTEXITCODE")
        .arg(PowerShell::singleQuote(certutil), PowerShell::singleQuote(cert), PowerShell::singleQuote(subject));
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
        m_cert->setChecked(m_certInstalled);
        return;
    }

    if (checked) {
        const QString existing = findCaCert();
        const bool needGenerate = existing.isEmpty();
        const quint16 generatePort = m_cfg.httpsPort != 0 ? m_cfg.httpsPort : ServerConfig::kDefaultHttpsPort;
        if (!confirmCertInstall(needGenerate, generatePort)) {
            m_cert->setChecked(m_certInstalled);
            return;
        }
        if (!existing.isEmpty()) {
            beginCertInstall(existing);
            return;
        }

        // ca.crt 由 server 在 HTTPS 模式下启动后生成：端口为 0 时自动启用默认 HTTPS 端口
        if (m_cfg.httpsPort == 0) {
            const quint16 previousHttpsPort = m_cfg.httpsPort;
            m_cfg.httpsPort = generatePort;
            m_updatingFields = true;
            m_httpsPort->setValue(m_cfg.httpsPort);
            m_updatingFields = false;
            QSettings s;
            m_cfg.save(&s);
            s.sync();
            if (s.status() != QSettings::NoError) {
                m_cfg.httpsPort = previousHttpsPort;
                m_updatingFields = true;
                m_httpsPort->setValue(previousHttpsPort);
                m_updatingFields = false;
                onLog(tr("保存 HTTPS 配置失败，无法生成 ca.crt"));
                m_cert->setChecked(m_certInstalled);
                return;
            }
        }
        m_mgr.setConfig(m_cfg);
        bool launched = true;
        if (m_mgr.running())
            m_mgr.restart();
        else
            launched = m_mgr.start();
        if (!launched) {
            onLog(tr("无法启动 server，不能生成 ca.crt：%1").arg(m_mgr.lastError()));
            m_cert->setChecked(m_certInstalled);
            updateStatusUI(m_mgr.state());
            updateSubText(m_mgr.state());
            return;
        }
        onLog(tr("ca.crt 需在 HTTPS 模式下启动 server 生成：使用 HTTPS 端口 %1，等待证书生成…")
                  .arg(m_cfg.httpsPort));
        refreshHttpsHint();
        updateStatusDetails();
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
        m_cert->setChecked(m_certInstalled);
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
    m_certInstalled = installed;
    m_certInfo = CertHelpers::readCertificate(findCaCert());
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
    refreshCertificateState();
    const bool success = m_certInstalling ? m_certInstalled : !m_certInstalled;
    showConfigFeedback(message, success);
}

/* ---------- 日志与状态 ---------- */
void MainWindow::onLog(const QString &line)
{
    const int oldValue = m_log->verticalScrollBar()->value();
    m_log->appendPlainText(line);
    if (m_logAutoScroll)
        m_log->verticalScrollBar()->setValue(m_log->verticalScrollBar()->maximum());
    else
        m_log->verticalScrollBar()->setValue(oldValue);
    appendLogFile(line);
    qInfo("%s", qUtf8Printable(line));
}

void MainWindow::onStateChanged(ServerManager::State state)
{
    updateStatusUI(state);
    updateSubText(state);
    updateStatusDetails();
}

void MainWindow::closeEvent(QCloseEvent *e)
{
    if (!m_quitting && QSystemTrayIcon::isSystemTrayAvailable()) {
        hide(); // 关窗缩托盘，server 继续跑
        e->ignore();
        QSettings s;
        if (!s.value(QStringLiteral("ui/trayHintShown"), false).toBool()) {
            s.setValue(QStringLiteral("ui/trayHintShown"), true);
            if (m_tray) {
                m_tray->showMessage(tr("UNMDesk"),
                                    tr("程序已最小化到托盘，server 仍在后台运行。双击托盘图标可重新打开。"),
                                    QSystemTrayIcon::Information, 5000);
            }
        }
        return;
    }
    if (m_dirty) {
        const auto answer = QMessageBox::question(
            this, tr("未保存的更改"),
            tr("配置页有未保存的更改，退出将丢弃这些修改。\n\n确定退出吗？"),
            QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
        if (answer != QMessageBox::Yes) {
            e->ignore();
            return;
        }
        setDirty(false);
    }
    m_mgr.stop();
    if (m_logFile.isOpen())
        m_logFile.close();
    e->accept();
}
