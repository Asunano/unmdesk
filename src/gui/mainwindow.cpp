#include "gui/mainwindow.h"

#include <QApplication>
#include <QCloseEvent>
#include <QMenu>
#include <QSettings>
#include <QStyle>
#include <QVBoxLayout>

#include "gui/configdialog.h"

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
{
    setWindowTitle(QStringLiteral("UNMDesk"));
    resize(640, 420);

    QSettings s;
    m_cfg.load(&s);
    m_mgr.setConfig(m_cfg);

    auto *central = new QWidget(this);
    auto *layout = new QVBoxLayout(central);

    m_status = new QLabel(this);
    layout->addWidget(m_status);

    m_log = new QPlainTextEdit(this);
    m_log->setReadOnly(true);
    m_log->setMaximumBlockCount(2000);
    layout->addWidget(m_log, 1);

    auto *buttons = new QHBoxLayout;
    m_startStop = new QPushButton(this);
    auto *btnCfg = new QPushButton(tr("配置…"), this);
    buttons->addWidget(m_startStop);
    buttons->addWidget(btnCfg);
    layout->addLayout(buttons);
    setCentralWidget(central);

    connect(m_startStop, &QPushButton::clicked, this, &MainWindow::onStartStop);
    connect(btnCfg, &QPushButton::clicked, this, &MainWindow::onConfig);
    connect(&m_mgr, &ServerManager::log, this, &MainWindow::onLog);
    connect(&m_mgr, &ServerManager::stateChanged, this, &MainWindow::onStateChanged);

    onStateChanged(false);
    buildTray();

    // 启动即自动拉起 server（配置合法的话）；失败只记日志不弹窗
    m_mgr.start();
}

MainWindow::~MainWindow()
{
    m_mgr.stop();
}

void MainWindow::buildTray()
{
    m_trayMenu = new QMenu(this);
    m_trayMenu->addAction(tr("打开主界面"), this, &QWidget::showNormal);
    m_trayMenu->addAction(tr("配置…"), this, &MainWindow::onConfig);
    m_trayMenu->addAction(tr("启动/停止"), this, &MainWindow::onStartStop);
    m_trayMenu->addSeparator();
    m_trayMenu->addAction(tr("退出"), qApp, [this]() {
        m_quitting = true;
        close();
        qApp->quit();
    });

    m_tray = new QSystemTrayIcon(style()->standardIcon(QStyle::SP_MediaPlay), this);
    m_tray->setContextMenu(m_trayMenu);
    m_tray->setToolTip(QStringLiteral("UNMDesk"));
    connect(m_tray, &QSystemTrayIcon::activated, this, &MainWindow::onTrayActivated);
    m_tray->show();
}

void MainWindow::onTrayActivated(QSystemTrayIcon::ActivationReason reason)
{
    if (reason == QSystemTrayIcon::DoubleClick || reason == QSystemTrayIcon::Trigger)
        showNormal();
}

void MainWindow::closeEvent(QCloseEvent *e)
{
    if (!m_quitting && m_tray && m_tray->isVisible()) {
        hide(); // 最小化到托盘，server 继续跑
        e->ignore();
        return;
    }
    m_mgr.stop();
    e->accept();
}

void MainWindow::onConfig()
{
    ConfigDialog dlg(m_cfg, this);
    if (dlg.exec() != QDialog::Accepted)
        return;
    m_cfg = dlg.config();
    QSettings s;
    m_cfg.save(&s);
    m_mgr.setConfig(m_cfg);
    if (m_mgr.running())
        m_mgr.restart(); // 改配置后热重启 server
    onLog(QStringLiteral("配置已保存并应用"));
}

void MainWindow::onStartStop()
{
    if (m_mgr.running())
        m_mgr.stop();
    else
        m_mgr.start();
}

void MainWindow::onLog(const QString &line)
{
    m_log->appendPlainText(line);
    qInfo("%s", qUtf8Printable(line)); // CLI 排查时同步透出
}

void MainWindow::onStateChanged(bool running)
{
    if (running) {
        m_status->setText(tr("● 运行中 — 代理地址 %1:%2").arg(m_cfg.host).arg(m_cfg.port));
        m_startStop->setText(tr("停止"));
    } else {
        m_status->setText(tr("○ 已停止"));
        m_startStop->setText(tr("启动"));
    }
}
